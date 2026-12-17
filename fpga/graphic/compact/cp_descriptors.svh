// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

wire [32:0] end_a = {1'b0,pa} + 33'd786432;
wire [32:0] end_b = {1'b0,pb} + 33'd786432;
task automatic check_frame;
	begin
		if (state == FRAME_CHECK) begin
			if (tail || |(pa[1:0] | pb[1:0]) || |(flags & ~32'h11) ||
				(flags[4] && !pair_valid))
				refuse(DESC);
			else
				state <= FRAME_PAIR;
		end else if (end_a > 16777216 || end_b > 16777216 ||
			(pair_valid && {1'b0,pa} < end_b && {1'b0,pb} < end_a))
			refuse(BOUNDS);
		else
			read_desc(SURFACE,16,15);
	end
endtask

wire [2:0] bind_id = imm[2:0];
wire [2:0] fmt = d3[2:0];
wire [2:0] space_id = d3[6:4];
wire [2:0] role = d3[14:12];
wire back_page = !fronts;
wire [3:0] row_length = {1'b0,arg0[10:8]} + 4'd1;

wire [5:0] alu_op = q[31:26];
wire pop_repeat = alu_op == 25;
wire numeric_out = alu_op == 26;
wire [7:0] pair_pc = n[8:1];
wire invalid_pair = !pair_ok(pending_fetch,q) ||
	(alu_op == 24 && repeat_depth == 2) ||
	(pop_repeat && (!repeat_depth || pair_pc == repeat_pc[!repeat_depth[0]] + 8'd1)) ||
	(n == final_n && (alu_op == 24 || repeat_depth != {1'b0,pop_repeat})) ||
	(numeric_out && (indexed_op || n != final_n));
wire [35:0] surface_rows = (d1[28:16]-13'd1) * d2[23:0];
wire [24:0] surface_end = {1'b0,d0[23:0]} + surface_rows[24:0] + byte_count(d1[12:0],fmt);
wire [1:0] element_shift = imm[6:5] < 2 ? 0 : imm[6:5]-1'b1;
wire [12:0] elements = d1[12:0] >> element_shift;

task automatic program_word;
	begin
		if (n[0] && invalid_pair)
			refuse(DESC);
		else begin
			// Match only NOP/LDI Rx,imm then NOP/OUT Rx.
			case (n)
				0: constant_program <= last_pc == 1 && q == 0;
				1: begin
					constant_program <= constant_program && q[31:26] == 19 && q[22:16] == 7'h08;
					fill_rd <= q[25:23];
					fill_color <= q[7:0];
				end
				2: constant_program <= constant_program && q == 0;
				3: constant_program <= constant_program && q == {6'd23,3'd0,fill_rd,20'd0};
				default: constant_program <= 0;
			endcase
			if (n[0]) begin
				if (alu_op == 24) begin
					repeat_pc[repeat_depth[0]] <= pair_pc;
					repeat_depth <= repeat_depth + 1'b1;
				end else if (pop_repeat)
					repeat_depth <= repeat_depth - 1'b1;
				if (alu_op == 23) indexed_op <= 1;
				if (numeric_out) numerical <= 1;
				if (q[31:26] == 18)
					need_table[q[1:0]] <= 1;
			end else begin
				pending_fetch <= q;
				if (q[31:28] == 4) indexed_op <= 1;
				if (q[31:28] == 1)
					need_tex[q[22:20]] <= 1;
				if (q[31:28] == 1 && |q[19:17])
					need_numeric[q[22:20]] <= 1;
				if (q[31:28] == 2 || q[31:28] == 3)
					need_four[q[22:20]] <= 1;
				if (q[31:28] == 2)
					need_map[q[19:17]] <= 1;
			end
			config_word(9'd32+{4'd0,n[4:0]},q,NEXT_D);
		end
	end
endtask

task automatic descriptor_word;
	begin
		state <= NEXT_D;
		case (n)
			0: d0 <= q;
			1: d1 <= q;
			2: d2 <= q;
			3: d3 <= q;
			default: if (n >= (action == FRAME ? 6 : 4) && q != 0)
				tail <= 1;
		endcase
		case (action)
			FRAME: case (n)
				0: pa <= q;
				1: pb <= q;
				5: flags <= q;
				default: ;
			endcase
			BIND: config_word(9'd64+{4'd0,bind_id,n[1:0]},q,NEXT_D);
			PROGRAM: program_word();
			UNIF: config_word({4'd0,arg0[4:0]}+n,q,NEXT_D);
			RTABLE: config_word({1'b1,imm[9:8],n[5:0]},q,NEXT_D);
			SKIP_BIT: skip_clear <= !q[imm[12:8]];
			SPRITE: sprite_words[n[3:0]] <= q;
			default: ;
		endcase
	end
endtask

task automatic bind_surface;
	begin
		if (imm[12:8] == 0 || !d3[31])
			refuse(DESC);
		else if (role >= 3)
			refuse(TRANSFER);
		else begin
			bindings[bind_id] <= {3'd0,imm[12:8]};
			tex4[bind_id] <= space_id == 1 && fmt == 2;
			tex8[bind_id] <= space_id == 1 && fmt == 3;
			maps[bind_id] <= space_id == 2;
			inputs[bind_id] <= space_id == 1;
			managed[bind_id] <= d3[9];
			bound_start[bind_id] <= {1'b0,d0[23:0]};
			bound_end[bind_id] <= surface_end;
			high_input[bind_id] <= d0[23];
		end
	end
endtask

task automatic set_target;
	begin
		if (imm[4:0] == 0 || !d3[31] || fmt != 3)
			refuse(DESC);
		else if (space_id != 0 || role >= 3)
			refuse(TRANSFER);
		else if (imm[6:5] != 0 && (role != 0 || |d0[1:0] || |d2[1:0] ||
			(elements << element_shift) != d1[12:0]))
			refuse(TRANSFER);
		else if (elements > 1024)
			refuse(BOUNDS);
		else begin
			target_width <= elements[10:0];
			target_bytes <= d1[12:0];
			result_format <= imm[6:5];
			populated <= 0;
			target_end <= surface_end;
			target_height <= d1[28:16];
			band_base <= d0[23:0] + (role != 0 ? pages[back_page*24+:24] : 24'd0);
			band_stride <= d2[23:0];
			band_height <= arg0[10:0];
			body_pc <= next_pc[9:0];
			bank <= 0;
			band_top <= 0;
			band_open <= 1;
			config_word(29,{30'd0,imm[6:5]},BAND_PREP);
		end
	end
endtask

wire [12:0] lut_bytes = op == VTAB ? 13'd256 : imm[12] ? 13'd64 : 13'd1024;
wire [32:0] lut_end = {1'b0,d0} + {20'd0,lut_bytes};
task automatic lookup_source;
	begin
		if (imm[4:0] == 0 || !d3[31] || fmt != 3)
			refuse(DESC);
		else if (space_id != 0 || role != 0 || |d0[1:0])
			refuse(TRANSFER);
		else if (d1[12:0] < lut_bytes)
			refuse(BOUNDS);
		else if (pair_valid && ((d0 < end_a && pa < lut_end) || (d0 < end_b && pb < lut_end)))
			refuse(TRANSFER);
		else begin
			if (op == VTAB) tables[imm[9:8]] <= 1;
			lut_index <= imm[12] ? {imm[11:8],4'd0} : 0;
			lut_last <= op == VTAB ? 8'd63 : imm[12] ? {imm[11:8],4'hf} : 8'hff;
			state <= LUT_REQ;
		end
	end
endtask

task automatic next_descriptor;
	begin
		if (n < final_n) begin
			n <= n + 1'b1;
			state <= REQ;
		end else begin
			state <= ADVANCE;
			case (action)
				FRAME: state <= (CHECK || metadata) ? FRAME_CHECK : INIT;
				SURFACE: state <= SURF_START;
				BIND: bind_surface();
				SKIP_BIT: state <= SKIP_READ;
				RTEX: if (byte_count(d1[12:0],fmt) < {7'd0,row_length,2'b00})
					refuse(STATE);
				else begin
					row_first <= arg0[4:0];
					row_count <= row_length;
					row_limit <= d1[28:16];
					row_pitch <= d2[23:0];
					row_base <= d0[23:0];
					row_end <= surface_end;
					uniform_managed <= d3[9];
				end
				LOOKUP: lookup_source();
				BAND_TARGET: set_target();
				SPRITE: if (d3[0]) begin
					u <= 0;
					state <= SPR_U;
				end
				TRANSFER_DESC: read_desc(SRC,{3'b0,src_slot,4'b0},3);
				SRC: read_desc(DST,{3'b0,dst_slot,4'b0},3);
				DST: state <= X_START;
				default: ;
			endcase
		end
	end
endtask
