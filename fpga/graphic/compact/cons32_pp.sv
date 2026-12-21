// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// One four-lane array shared by general, arithmetic and interleaved draws.
module cons32_pp #(
	parameter bit WITH_SAMPLER = 1,
	parameter bit COMPACT = 1,
	parameter bit STREAM = 0
) (
	input logic clk, reset,
	input logic cfg_we,
	input logic [6:0] cfg_addr,
	input logic [31:0] cfg_data,
	input logic start, vector_mode, texture_mode,
	output logic [33:0] table_index,
	input logic [31:0] table_data,
	input logic [7:0] group_x,
	input logic [11:0] row_y,
	input logic [3:0] active,
	input logic [31:0] dst,
	input logic [3:0] last_pc,
	output logic idle,
	output logic req_valid,
	output logic [1:0] req_kind,
	output logic [2:0] req_slot,
	output logic [3:0] req_mask,
	output logic [95:0] req_offset,
	input logic req_ready, rsp_valid, rsp_fault,
	input logic [3:0] rsp_present,
	input logic [63:0] rsp_data,
	output logic out_valid, out_fault,
	output logic [3:0] out_mask,
	output logic [31:0] out_data,
	input logic out_ready
);
	typedef enum logic [4:0] {
		IDLE, DECODE, GET_ALU, EVALUATE, RETIRE, RESULT,
		SEED, MULTIPLY, ACCUM, SPREAD, NORMALIZE, DIV_INIT, DIV_STEP, DIV_END,
		ADDRESS, TEX_ADDR, SPR_ADDR, MAP_ADDR, TILE_ADDR, REQUEST, RESPONSE, SAMPLE, DIV_TRY, WAIT_TILE
	} phase_t;
	phase_t phase, front;
	localparam logic [1:0] INPUT_BYTE = 0, MAP_WORD = 1, REMAP_BYTE = 2;
	localparam logic [3:0] TEX = 1, TILE = 2, SPR = 3, DST = 4;
	logic [31:0] uniforms [0:27];
	logic [31:0] shape [0:7], layout_word [0:7];
	(* ramstyle = "M10K, no_rw_check" *) logic [31:0] code_f [0:255];
	// Pack seven I-stage selector bits alongside the ALU in a 256 x 40 RAM.
	(* ramstyle = "M10K, no_rw_check" *) logic [38:0] code_a [0:255];
	logic [6:0] load_selectors, r_selectors;
	logic [31:0] fetch, next_alu, alu, original, selected_uniform;
	logic [7:0] pc, final_pc;
	logic [3:0] mask, predicate;
	logic [7:0] gx;
	logic [11:0] gy;
	wire [3:0] fop = fetch[31:28];
	wire [1:0] mode = fetch[24:23];
	wire [2:0] binding_s = fetch[22:20];
	wire [5:0] aop = alu[31:26];
	wire launch = idle && start && !cfg_we;
	// The front stage owns the PC, sampler and next coordinates. Only
	// handoff can change the execution stage's slot and group identity.
	logic [7:0] exec_x;
	logic [11:0] exec_y;
	logic [3:0] exec_mask;
	logic [3:0] fetch_rd;
	logic [2:0] alu_high;
	logic last, byte_tex;
	wire fresh;
	wire [31:0] initial_dst = launch ? dst : original;
	wire memory_op = WITH_SAMPLER && fop != 0 && fop != DST;
	wire reg_fetch = memory_op && mode == 2;
	wire available = phase == IDLE;
	wire plain = front == DECODE && !memory_op;
	wire address_done = front == TEX_ADDR || front == SPR_ADDR || front == MAP_ADDR;

	assign fresh = (launch && !texture_mode && !vector_mode && available) || finishing;
	wire handoff = !texture_mode && available && (plain || address_done);
	wire advance = (handoff && front != MAP_ADDR) || phase == TILE_ADDR;
	`include "pp_compute.svh"
	wire slow_wrap;
	logic axis_y, r_valid;
	`include "pp_prefetch.svh"
	`include "pp_groups.svh"
	wire [5:0] next_op = next_alu[31:26];
	wire short_alu = fop == 0 && next_op != 20;
	wire read_fetch = available && front == DECODE && reg_fetch;
	wire early = !texture_mode && available && plain && short_alu;
	wire read_regs, v_read_enable;
	assign read_regs = r_read || read_fetch || early || phase == GET_ALU || v_read_enable;
	wire [31:0] operands = (r_read || early || v_read_enable) ? next_alu : alu;
	wire [2:0] high_regs = r_read ? r_selectors[2:0] : early || v_read_enable ? fetch[7:5] : alu_high;
	wire [3:0] ra = read_fetch ? {fetch[9],fetch[16:14]} : {high_regs[1],operands[22:20]};
	wire [3:0] rb = read_fetch ? {fetch[8],fetch[13:11]} : {high_regs[0],operands[18:16]};
	wire immediate = !read_fetch && operands[19];
	// Configuration and execution cannot overlap, so no read/write bypass is needed.
	(* ramstyle = "M10K, no_rw_check" *) logic [31:0] uniform_lut [0:31];
	logic [4:0] uniform_index;
	logic [15:0] written;
	wire store_dst = handoff && plain && fop == DST;
	// A typed TEX remains with the general sampler until its final byte.
	// The next instruction can already occupy the front end.
	logic [2:0] sample_type;
	logic [1:0] byte_index;
	wire [1:0] last_byte = sample_type[2] ? 3 : sample_type[1] ? 1 : 0;
	wire gather_more = phase == SAMPLE && byte_index != last_byte;
	wire sample_complete = phase == SAMPLE && !gather_more;
	wire store_fetch = store_dst || sample_complete;
	always_ff @(posedge clk) begin
		if (reset || handoff) begin
			sample_type <= !reset && fop == TEX ? fetch[19:17] : 3'd0;
			byte_index <= 0;
		end else if (gather_more)
			byte_index <= byte_index + 1'b1;
	end
	wire store_alu = phase == RETIRE && aop != 0 && aop < 23 && !(aop >= 13 && aop <= 16);
	`include "pp_arithmetic.svh"
	assign v_read_enable = v_read;
	wire [3:0] wr = w_write ? w_rd : v_write ? {1'b0,v_rd} : store_dst ? {fetch[10],fetch[27:25]} :
		store_fetch ? fetch_rd : {alu_high[2],alu[25:23]};
	always_ff @(posedge clk) begin
		if (fresh)
			written <= 0;
		else if (v_read) begin
			if (v_new)
				written <= 0;
			else if (v_produce)
				written[{1'b0,alu[25:23]}] <= 1;
		end else if (store_fetch || store_alu)
			written[wr] <= 1;
	end
	logic [31:0] arg_a [0:3], arg_b [0:3], value [0:3];
	logic [7:0] sample_byte [0:3];
	logic [3:0] present;
	logic [63:0] reply;
	wire accepted_reply = phase == RESPONSE && rsp_valid;
	wire fail = (accepted_reply && rsp_fault);

	assign idle = texture_mode ? !live[next_ctx] : vector_mode ? v_step && !v_more :
		front == IDLE && (STREAM || available);
	wire normal_read = !texture_mode && (launch || v_issue || (advance && !end_group));
	assign req_valid = texture_mode ? offered : phase == REQUEST && |req_mask;
	assign out_valid = texture_mode ? ctx_output : vector_mode ? v_output : phase == RESULT;

	always_ff @(posedge clk) begin
		if (!reset && idle && available && cfg_we) begin
			if (cfg_addr < 28) begin
				uniforms[cfg_addr[4:0]] <= cfg_data;
				uniform_lut[cfg_addr[4:0]] <= cfg_data;
			end
			if (cfg_addr[6:5] == 1) begin
				if (cfg_addr[0])
					code_a[load_pc] <= {load_selectors,cfg_data};
				else begin
					code_f[load_pc] <= cfg_data;
					load_selectors <= {cfg_data[10],cfg_data[27:25],cfg_data[7:5]};
				end
			end
			if (cfg_addr[6:4] == 4) begin
				if (cfg_addr[0])
					layout_word[cfg_addr[3:1]] <= cfg_data;
				else
					shape[cfg_addr[3:1]] <= cfg_data;
			end
		end
		if (t_start) begin
			{gx,gy,mask} <= location[t_id];

		end
		if (admit) final_pc <= {pc_high,last_pc};
		if (launch && !texture_mode) begin
			gx <= group_x;
			gy <= row_y;
			mask <= active;
			original <= dst;
			final_pc <= {pc_high,last_pc};
		end
		if (normal_read) pc <= read_pc;
		if (normal_read || t_start) fetch <= code_f[texture_mode ? t_pc : read_pc];
		if (normal_read || i_start)
			{r_selectors,next_alu} <= code_a[texture_mode ? selected_pc : read_pc];
		if (r_read) begin
			alu <= next_alu;
			alu_high <= r_selectors[2:0];
			{exec_x,exec_y,exec_mask} <= location[r_id];
		end else if (handoff || v_read) begin
			alu <= next_alu;
			uniform_index <= next_alu[4:0];
			fetch_rd <= {fetch[10],fetch[27:25]};
			alu_high <= fetch[7:5];
			exec_x <= gx;
			exec_y <= gy;
			exec_mask <= mask;
			last <= pc == final_pc;
		end
		if (phase == REQUEST && req_mask == 0)
			present <= 0;
		if (accepted_reply) begin
			reply <= rsp_data;
			present <= rsp_present & req_mask;
		end
	end

	// A single registered read port lets synthesis place the table in M10K.
	// Two read sites with different addresses left it in registers.
	wire [4:0] uniform_addr = r_read || v_read ? next_alu[4:0] : uniform_index;
	always_ff @(posedge clk) begin
		if (r_read || phase == GET_ALU || v_read)
			selected_uniform <= COMPACT || r_read ? uniform_lut[uniform_addr] : uniforms[alu[4:0]];
	end

	`include "pp_alu.svh"
	logic [1:0] term;
	logic [5:0] remaining;
	wire reuse_seed;
	wire [3:0] near_wrap;
	wire all_near = &(near_wrap | ~mask);
	wire direct_out = sample_complete && last && aop == 23 && {alu_high[1],alu[22:20]} == fetch_rd;
	// A busy request holds its entire payload, including nibble selectors.
	wire blocked = !available && front == DECODE && reg_fetch;
	genvar i;
	generate
	if (WITH_SAMPLER) begin : sampler_path
		`include "pp_sampler.svh"
	end else begin : alu_diagnostic
		// Physically omit address and texel work in the area control.
		assign slow_wrap = 0;
		assign near_wrap = 0;
		assign byte_tex = 0;
		assign reuse_seed = 0;
		assign axis_y = 0;
		assign remaining = 0;
		assign term = 0;
		assign req_kind = REMAP_BYTE;
		assign req_slot = {1'b0, alu[1:0]};
		assign req_mask = exec_mask;
		for (i = 0; i < 4; i = i + 1) begin : table_address
			assign sample_byte[i] = 0;
			assign req_offset[24*i+:24] = {16'd0, arg_a[i][7:0]};
		end
	end
	endgenerate

	assign table_index[33:32] = alu[1:0];
	// All four lanes share the same FETCH destinations and addresses.
	wire [3:0] read_group = texture_mode ? read_id : 4'd0;
	wire [7:0] read_a = {read_group,ra};
	wire [7:0] read_b = {read_group,rb};
	wire [31:0] fetch_a, fetch_b;
	pp_banks samples (
		.clk,.write(w_fetch),.read_en(read_regs),.address({w_id,w_fd}),
		.read_a,.read_b,.data(w_sample),.qa(fetch_a),.qb(fetch_b)
	);
	genvar k;
	generate
	for (k = 0; k < 4; k = k + 1) begin : lane
		wire [7:0] sampled = sample_byte[k];
		logic [23:0] gathered;
		always_ff @(posedge clk)
			if (gather_more) gathered <= {sampled,gathered[23:8]};
		wire [7:0] extension = {8{sample_type[0] && sampled[7]}};
		wire [31:0] assembled = sample_type[2] ? {sampled,gathered} :
			sample_type[1] ? {extension,extension,sampled,gathered[23:16]} :
			{extension,extension,extension,sampled};
		wire [31:0] fetch_data = sample_complete ? assembled : {24'd0,original[k*8+:8]};
		wire [31:0] alu_data = aop == 18 ? {24'd0, present[k] ? reply[k*16+:8] : 8'd0} : value[k];
		// The following pair can be running REMAP while W retires an integer ALU.
		wire [31:0] retired = w_op == 18 ? {24'd0,table_data[k*8+:8]} : value[k];
		wire [31:0] wr_data = w_write ? retired : store_fetch ? fetch_data : alu_data;
		if (COMPACT) begin : local_ram
			`include "pp_registers.svh"
		end else begin : local_ff
			logic [31:0] regs [0:15];
			always_ff @(posedge clk) begin
				if (fresh) begin
					for (int r = 0; r < 16; r++)
						regs[r] <= 0;
				end else if (store_fetch || store_alu)
					regs[wr] <= wr_data;
				if (read_regs) begin
					arg_a[k] <= regs[ra];
					arg_b[k] <= immediate ? {16'd0, operands[15:0]} : regs[rb];
				end
			end
		end
		assign w_result[32*k+:32] = value[k];
		assign w_condition[k] = value[k][0];
		assign table_index[8*k+:8] = arg_a[k][7:0];
		wire [31:0] calculated = alu_result(aop, arg_a[k], arg_b[k], selected_uniform,
			{exec_x, k[1:0]}, exec_y, condition[k]);
		always_ff @(posedge clk) begin
			if (x_valid || phase == EVALUATE || v_run)
				value[k] <= x_valid && (aop == 23 || aop == 26) ? arg_a[k] : calculated;
			if (v_run) begin
				predicate[k] <= v_cmp ? calculated[0] : condition[k];
				if (v_last)
					indexed_data[k*8+:8] <= aop == 23 ? arg_a[k][7:0] : calculated[7:0];
			end else if (fresh) begin
				predicate[k] <= 1;
				indexed_data[k*8+:8] <= initial_dst[k*8+:8];
			end else if (direct_out && predicate[k] && exec_mask[k])
				indexed_data[k*8+:8] <= assembled[7:0];
			else if (phase == RETIRE) begin
				if (aop >= 13 && aop <= 16)
					predicate[k] <= value[k][0];
				if (aop == 23 && predicate[k] && exec_mask[k])
					indexed_data[k*8+:8] <= arg_a[k][7:0];
			end
		end
	end
	endgenerate

	always_ff @(posedge clk) begin
		if (reset || fresh || fail) begin
			indexed_mask <= 0;
			plain_fault <= fail && !reset;
		end else if (v_run && v_last) begin
			indexed_mask <= condition & exec_mask;
			plain_fault <= 0;
		end else if ((phase == RETIRE && aop == 23) || direct_out)
			indexed_mask <= indexed_mask | (predicate & exec_mask);
	end

	// The address stage may progress while an older instruction waits for
	// data. REG needs the old registers, so decode waits for retirement.
	always_ff @(posedge clk) begin
		if (reset || fail)
			front <= IDLE;
		else if (finish_coords) front <= t_start ? DECODE : IDLE;
		else if (hold_coords) front <= NORMALIZE;
		else if (t_start || (launch && !texture_mode && !vector_mode))
			front <= DECODE;
		else if (advance)
			front <= end_group ? IDLE : DECODE;
		else if (!blocked) case (front)
			DECODE: if (memory_op) front <= reuse_seed ? SPREAD : SEED;
			SEED: front <= mode == 1 ? MULTIPLY : NORMALIZE;
			MULTIPLY: front <= ACCUM;
			ACCUM: front <= term == 3 ? SPREAD : MULTIPLY;
			SPREAD: front <= NORMALIZE;
			NORMALIZE: front <= slow_wrap ? DIV_INIT : ADDRESS;
			DIV_INIT: front <= DIV_TRY;
			DIV_TRY: front <= all_near ? DIV_END : DIV_STEP;
			DIV_STEP: if (remaining == 1) front <= DIV_END;
			DIV_END: front <= axis_y ? ADDRESS : DIV_INIT;
			ADDRESS: front <= fop == TEX ? TEX_ADDR : (fop == SPR ? SPR_ADDR : MAP_ADDR);
			// Hold the map address while the previous group owns execution.
			MAP_ADDR: if (handoff) front <= WAIT_TILE;
			default: ;
		endcase
	end

	// One request owner and one register writer. The next address cannot
	// displace a stalled request, a map lookup, or a dependent REMAP.
	always_ff @(posedge clk) begin
		if (reset)
			phase <= IDLE;
		else case (phase)
			IDLE: if (handoff) begin
				if (control_pair) phase <= end_group ? RESULT : IDLE;
				else if (!plain) phase <= REQUEST;
				else phase <= short_alu ? EVALUATE : GET_ALU;
			end
			TILE_ADDR: phase <= REQUEST;
			REQUEST: begin
				if (req_mask == 0)
					// Empty maps still release WAIT_TILE via TILE_ADDR, without a bus request.
					phase <= req_kind == MAP_WORD ? TILE_ADDR : req_kind == REMAP_BYTE ? RETIRE : SAMPLE;
				else if (req_ready)
					phase <= RESPONSE;
			end
			RESPONSE: if (rsp_valid) begin
				if (rsp_fault)
					phase <= RESULT;
				else case (req_kind)
					MAP_WORD: phase <= TILE_ADDR;
					REMAP_BYTE: phase <= RETIRE;
					default: phase <= SAMPLE;
				endcase
			end
			SAMPLE: phase <= gather_more ? REQUEST : direct_out ? RESULT : GET_ALU;
			GET_ALU: phase <= EVALUATE;
			EVALUATE: phase <= aop == 18 ? REQUEST : RETIRE;
			RETIRE: phase <= last ? RESULT : IDLE;
			RESULT: if (finishing) phase <= IDLE;
			default: phase <= IDLE;
		endcase
	end
endmodule
