// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

wire [2:0] nargs = argc(q[31:24]);
wire [10:0] following = {1'b0,index} + 11'd1 + {8'b0,nargs};
task automatic header;
	begin
		budget <= budget - 1'b1;
		op <= q[31:24];
		imm <= q[15:0];
		next_pc <= following;
		if ((CHECK || SINGLE) && budget == 0)
			refuse(CAP);
		else if ((CHECK || SINGLE) && (nargs[2] || q[23:16] != {5'd0,nargs}))
			refuse(ENC);
		else if ((CHECK || SINGLE) && following > 1024)
			refuse(TARGET);
		else
			state <= nargs == 0 ? EXECUTE : ARG1;
	end
endtask

task automatic skip_next;
	begin
		if (q[31:24] == LOOP || q[31:24] == ENDL || q[31:24] == RET ||
			q[31:24] == BANDS || q[31:24] == ENDB)
			refuse(NEST);
		else begin
			state <= ADVANCE;
			if (skip_clear) begin
				budget <= budget - 1'b1;
				if (budget == 0 || nargs[2] || q[23:16] != {5'd0,nargs} || following >= 1024) begin
					index <= index + 1'b1;
					refuse(budget == 0 ? CAP : nargs[2] || q[23:16] != {5'd0,nargs} ? ENC : TARGET);
				end else
					next_pc <= following + 1'b1;
			end
		end
	end
endtask

task automatic flow;
	begin
		case (op)
			STOP: if (imm != 0)
				refuse(ENC);
			else if (loops != 0 || calls != 0 || band_open)
				refuse(NEST);
			else
				state <= FINISH;
			JUMP,CALL: if (imm >= 1024 || imm[9:0] <= index)
				refuse(TARGET);
			else if (op == CALL && calls == 4)
				refuse(NEST);
			else begin
				if (op == CALL) begin
					returns[calls[1:0]] <= next_pc[9:0];
					depths[calls[1:0]] <= loops;
					calls <= calls + 1'b1;
				end
				next_pc <= imm[10:0];
			end
			RET: if (imm != 0)
				refuse(ENC);
			else if (calls == 0 || loop_base != loops)
				refuse(NEST);
			else begin
				calls <= calls - 1'b1;
				next_pc <= {1'b0,returns[top_call]};
			end
			LOOP: if (imm == 0 || imm > 255)
				refuse(ENC);
			else if (loops == 2)
				refuse(NEST);
			else begin
				iterations[loops[0]] <= imm[7:0];
				loop_pc[loops[0]] <= next_pc[9:0];
				loops <= loops + 1'b1;
			end
			ENDL: if (imm != 0)
				refuse(ENC);
			else if (loops == loop_base)
				refuse(NEST);
			else if (iterations[top_loop] == 1)
				loops <= loops - 1'b1;
			else begin
				iterations[top_loop] <= iterations[top_loop] - 1'b1;
				next_pc <= {1'b0,loop_pc[top_loop]};
			end
			SKIPZ: if (|imm[15:13])
				refuse(ENC);
			else if (imm[7:0] < 32)
				refuse(DESC);
			else if (index == 1023)
				refuse(TARGET);
			else
				read_desc(SKIP_BIT,{imm[7:0],4'd3},0);
			default: refuse(ENC);
		endcase
	end
endtask

wire [5:0] uniform_end = {1'b0,arg0[4:0]} + {2'd0,arg0[11:8]};
wire [4:0] slot_end = {1'b0,arg0[19:16]} + {1'b0,arg0[11:8]};
task automatic change_state;
	begin
		case (op)
			SURF: if (|(imm & 16'he0f8))
				refuse(ENC);
			else
				read_desc(BIND,{3'd0,imm[12:8],4'd0},3);
			PROG: if (imm[7:0] < 32 || {1'b0,imm[7:0]} + {4'd0,imm[15:11]} > 255)
				refuse(DESC);
			else begin
				program_set <= 1;
				need_tex <= 0;
				need_numeric <= 0;
				need_four <= 0;
				need_map <= 0;
				need_table <= 0;
				last_pc <= imm[11:8];
				repeat_depth <= 0;
				indexed_op <= 0;
				numerical <= 0;
				read_desc(PROGRAM,{imm[7:0],4'd0},{imm[15:8],1'b1});
				config_word(28,{24'd0,imm[15:8]},REQ);
			end
			UNI: if (imm >= 28)
				refuse(ENC);
			else
				config_word(imm[8:0],arg0,ADVANCE);
			UNIL: if (|imm[15:8])
				refuse(ENC);
			else if (imm < 32)
				refuse(DESC);
			else if (|(arg0 & 32'hfff0f0e0) || uniform_end >= 28 || slot_end >= 16)
				refuse(ENC);
			else
				read_desc(UNIF,{imm[7:0],arg0[19:16]},{2'b0,arg0[11:8]});
			ROWTAB: if (|(imm & 16'hfef8) || |(arg0 & 32'hfffff8e0) || uniform_end >= 28)
				refuse(ENC);
			else if (!imm[8])
				row_count <= 0;
			else if (!inputs[bind_id])
				refuse(STATE);
			else
				read_desc(RTEX,{bindings[bind_id],4'b0},3);
			VTAB,VPAL: if (|(imm & (op == VTAB ? 16'hfce0 : imm[12] ? 16'he0e0 : 16'hffe0)))
				refuse(ENC);
			else
				read_desc(LOOKUP,{3'd0,imm[4:0],4'b0},3);
			RTAB: if (|imm[15:10])
				refuse(ENC);
			else if (imm[7:0] < 32 || imm[7:0] > 252)
				refuse(DESC);
			else begin
				tables[imm[9:8]] <= 1;
				if (!CHECK)
					read_desc(RTABLE,{imm[7:0],4'd0},63);
			end
			default: refuse(ENC);
		endcase
	end
endtask

task automatic close_band;
	begin
		populated <= 0;
		if (bottom < target_height) begin
			band_top <= bottom;
			next_pc <= {1'b0,body_pc};
			bank <= !bank;
		end else
			band_open <= 0;
		state <= ADVANCE;
	end
endtask
task automatic execute_op;
	begin
		state <= ADVANCE;
		if (job && (op == VPAL || op == DRAWD || (op >= 48 && op != FENCE) || (op == BANDS && !imm[6:5])))
			refuse(STATE);
		else case (op)
			STOP,JUMP,CALL,RET,LOOP,ENDL,SKIPZ: flow();
			SURF,PROG,UNI,UNIL,ROWTAB,RTAB,VTAB,VPAL: change_state();
			BANDS: if (imm > 127 || arg0 == 0 || arg0 > 1024)
				refuse(ENC);
			else if (band_open || loops != 0 || calls != 0)
				refuse(NEST);
			else
				read_desc(BAND_TARGET,{3'd0,imm[4:0],4'b0},3);
			ENDB: if (imm != 0)
				refuse(ENC);
			else if (!band_open || loops != 0 || calls != 0)
				refuse(NEST);
			else if (result_format != 0 && !populated)
				refuse(STATE);
			else if (CHECK)
				close_band();
			else begin
				beat <= 0;
				state <= SEND;
			end
			DRAW,DRAWD: if (op == DRAW && (imm != 0 || !side_ok(arg1[15:0]) || !side_ok(arg1[31:16])))
				refuse(ENC);
			else if (op == DRAWD && |imm[15:8])
				refuse(ENC);
			else if (op == DRAWD && imm < 32)
				refuse(DESC);
			else if (!band_open || !bound || numerical != (result_format != 0) ||
				(numerical && (op == DRAWD || populated)))
				refuse(STATE);
			else if (numerical && (arg0 != 0 || arg1 != {3'd0,target_height,5'd0,target_width}))
				refuse(BOUNDS);
			else if (numerical) begin
				check_slot <= 0;
				state <= CHECK_INPUT;
			end
			else if (!CHECK) begin
				if (op == DRAWD)
					read_desc(SPRITE,{imm[7:0],4'd0},9);
				else
					state <= DRAW_BOX;
			end
			FENCE: if (imm != 0)
				refuse(ENC);
			else
				state <= BARRIER;
			default: if (|imm[15:8])
				refuse(ENC);
			else if (imm < 32)
				refuse(DESC);
			else if (op == 8'h31)
				refuse(TRANSFER);
			else
				read_desc(TRANSFER_DESC,{imm[7:0],4'd0},15);
		endcase
	end
endtask
