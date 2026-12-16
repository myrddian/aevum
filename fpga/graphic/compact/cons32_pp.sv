// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// In-order PP. Independent addresses may run ahead of memory and ALU retirement.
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
	logic [31:0] code_f [0:15], code_a [0:15];
	logic [31:0] fetch, next_alu, alu, original, selected_uniform;
	logic [3:0] pc, final_pc, mask, predicate;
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
	logic [2:0] fetch_rd;
	logic last, byte_tex;
	wire finishing = phase == RESULT && out_ready;
	wire fresh;
	wire [31:0] initial_dst = launch ? dst : original;
	wire memory_op = WITH_SAMPLER && fop != 0 && fop != DST;
	wire reg_fetch = memory_op && mode == 2;
	wire available = phase == IDLE;
	wire plain = front == DECODE && !memory_op;
	wire address_done = front == TEX_ADDR || front == SPR_ADDR || front == MAP_ADDR;
	`include "pp_prefetch.svh"
	assign fresh = (launch && !vector_mode && available && !stream_wait) || finishing;
	wire handoff = !texture_mode && available && (plain || address_done);
	wire advance = stream_advance || (handoff && front != MAP_ADDR) || phase == TILE_ADDR;
	wire [3:0] read_pc = launch ? 4'd0 : pc + 4'd1;
	wire [5:0] next_op = next_alu[31:26];
	wire short_alu = fop == 0 && next_op != 20;
	wire read_fetch = available && !stream_wait && front == DECODE && reg_fetch;
	wire early = !texture_mode && available && plain && short_alu;
	wire read_regs, v_read_enable;
	assign read_regs = read_fetch || early || phase == GET_ALU || v_read_enable;
	wire [31:0] operands = (early || v_read_enable) ? next_alu : alu;
	wire [2:0] ra = read_fetch ? fetch[16:14] : operands[22:20];
	wire [2:0] rb = read_fetch ? fetch[13:11] : operands[18:16];
	wire immediate = !read_fetch && operands[19];
	// Configuration and execution cannot overlap, so no read/write bypass is needed.
	(* ramstyle = "M10K, no_rw_check" *) logic [31:0] uniform_lut [0:31];
	logic [4:0] uniform_index;
	logic [7:0] written;
	wire store_dst = handoff && plain && fop == DST;
	wire store_fetch = store_dst || phase == SAMPLE;
	wire store_alu = phase == RETIRE && aop != 0 && aop != 23 && !(aop >= 13 && aop <= 16);
	`include "pp_arithmetic.svh"
	assign v_read_enable = v_read;
	wire [2:0] wr = v_write ? v_rd : store_dst ? fetch[27:25] : store_fetch ? fetch_rd : alu[25:23];
	always_ff @(posedge clk) begin
		if (fresh)
			written <= 0;
		else if (v_read) begin
			if (v_new)
				written <= 0;
			else if (v_produce)
				written[alu[25:23]] <= 1;
		end else if (store_fetch || store_alu)
			written[wr] <= 1;
	end
	logic [31:0] arg_a [0:3], arg_b [0:3], value [0:3];
	logic [7:0] sample_byte [0:3];
	logic [3:0] present;
	logic [63:0] reply;
	wire accepted_reply = phase == RESPONSE && rsp_valid;
	wire fail = (accepted_reply && rsp_fault) || tex_error;

	assign idle = vector_mode ? v_step && !v_more : front == IDLE && (STREAM || available);
	assign req_valid = texture_mode ? offered : phase == REQUEST && |req_mask;
	assign out_valid = vector_mode ? v_output : phase == RESULT;

	always_ff @(posedge clk) begin
		if (!reset && idle && available && cfg_we) begin
			if (cfg_addr < 28) begin
				uniforms[cfg_addr[4:0]] <= cfg_data;
				uniform_lut[cfg_addr[4:0]] <= cfg_data;
			end
			if (cfg_addr[6:5] == 1) begin
				if (cfg_addr[0])
					code_a[cfg_addr[4:1]] <= cfg_data;
				else
					code_f[cfg_addr[4:1]] <= cfg_data;
			end
			if (cfg_addr[6:4] == 4) begin
				if (cfg_addr[0])
					layout_word[cfg_addr[3:1]] <= cfg_data;
				else
					shape[cfg_addr[3:1]] <= cfg_data;
			end
		end
		if (launch) begin
			gx <= group_x;
			gy <= row_y;
			mask <= active;
			original <= dst;
			final_pc <= last_pc;
		end
		if (launch || v_issue || (advance && pc != final_pc)) begin
			pc <= read_pc;
			fetch <= code_f[read_pc];
			next_alu <= code_a[read_pc];
		end
		if (tex_pop) begin
			{last, exec_mask, exec_x, exec_y, fetch_rd, alu} <= record[59:0];
			uniform_index <= record[4:0];
		end else if (handoff || v_read) begin
			alu <= next_alu;
			uniform_index <= next_alu[4:0];
			fetch_rd <= fetch[27:25];
			exec_x <= gx;
			exec_y <= gy;
			exec_mask <= mask;
			last <= pc == final_pc;
		end
		if (phase == GET_ALU || v_read)
			selected_uniform <= COMPACT ? uniform_lut[v_read ? next_alu[4:0] : uniform_index] :
				uniforms[alu[4:0]];
		if (phase == REQUEST && req_mask == 0)
			present <= 0;
		if (accepted_reply) begin
			reply <= rsp_data;
			present <= rsp_present & req_mask;
		end
	end

	`include "pp_alu.svh"
	logic [1:0] term;
	logic axis_y;
	logic [5:0] remaining;
	wire slow_wrap, reuse_seed;
	wire [3:0] near_wrap;
	wire all_near = &(near_wrap | ~mask);
	wire direct_out = phase == SAMPLE && last && aop == 23 && alu[22:20] == fetch_rd;
	// A busy request holds its entire payload, including nibble selectors.
	wire blocked = (!available || stream_wait) && front == DECODE && reg_fetch;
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
		for (i = 0; i < 4; i = i + 1) begin : table_index
			assign sample_byte[i] = 0;
			assign req_offset[24*i+:24] = {16'd0, arg_a[i][7:0]};
		end
	end
	endgenerate

	// Staging FETCH and ALU writes lets both slots use one register write port.
	genvar k;
	generate
	for (k = 0; k < 4; k = k + 1) begin : lane
		wire [7:0] sampled = texture_mode ? fetched[k*8+:8] : sample_byte[k];
		wire [31:0] fetch_data = {24'd0, phase == SAMPLE ? sampled : original[k*8+:8]};
		wire [31:0] alu_data = aop == 18 ? {24'd0, present[k] ? reply[k*16+:8] : 8'd0} : value[k];
		wire [31:0] wr_data = store_fetch ? fetch_data : alu_data;
		if (COMPACT) begin : local_ram
			// Replicate a shallow RAM to obtain two reads. No read during a useful write.
			(* ramstyle = "MLAB, no_rw_check" *) logic [31:0] port_a [0:7], port_b [0:7];
			logic [31:0] qa, qb;
			logic [31:0] collision;
			always_ff @(posedge clk) begin
				if (v_write) collision <= value[k];
				if (store_fetch || store_alu || v_write) begin
					port_a[wr] <= wr_data;
					port_b[wr] <= wr_data;
				end
				if (read_regs) begin
					qa <= port_a[ra];
					qb <= port_b[rb];
				end
			end
			assign arg_a[k] = operand(sel_a,qa,value[k],collision);
			assign arg_b[k] = operand(sel_b,qb,value[k],collision);
		end else begin : local_ff
			logic [31:0] regs [0:7];
			always_ff @(posedge clk) begin
				if (fresh) begin
					for (int r = 0; r < 8; r++)
						regs[r] <= 0;
				end else if (store_fetch || store_alu)
					regs[wr] <= wr_data;
				if (read_regs) begin
					arg_a[k] <= regs[ra];
					arg_b[k] <= immediate ? {16'd0, operands[15:0]} : regs[rb];
				end
			end
		end
		wire [31:0] calculated = alu_result(aop, arg_a[k], arg_b[k], selected_uniform,
			{exec_x, k[1:0]}, exec_y, condition[k]);
		always_ff @(posedge clk) begin
			if (phase == EVALUATE || v_run) value[k] <= calculated;
			if (v_run) begin
				predicate[k] <= v_cmp ? calculated[0] : condition[k];
				if (v_last)
					out_data[k*8+:8] <= aop == 23 ? arg_a[k][7:0] : calculated[7:0];
			end else if (fresh) begin
				predicate[k] <= 1;
				out_data[k*8+:8] <= initial_dst[k*8+:8];
			end else if (direct_out && predicate[k] && exec_mask[k])
				out_data[k*8+:8] <= sampled;
			else if (phase == RETIRE) begin
				if (aop >= 13 && aop <= 16)
					predicate[k] <= value[k][0];
				if (aop == 23 && predicate[k] && exec_mask[k])
					out_data[k*8+:8] <= arg_a[k][7:0];
			end
		end
	end
	endgenerate

	always_ff @(posedge clk) begin
		if (reset || fresh || fail) begin
			out_mask <= 0;
			out_fault <= fail && !reset;
		end else if (v_run && v_last) begin
			out_mask <= condition & exec_mask;
			out_fault <= 0;
		end else if ((phase == RETIRE && aop == 23) || direct_out)
			out_mask <= out_mask | (predicate & exec_mask);
	end

	// The address stage may progress while an older instruction waits for
	// data. REG needs the old registers, so decode waits for retirement.
	always_ff @(posedge clk) begin
		if (reset || fail)
			front <= IDLE;
		else if (launch && !vector_mode)
			front <= DECODE;
		else if (advance)
			front <= pc == final_pc ? IDLE : DECODE;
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
			IDLE: if (tex_pop)
				phase <= tex_error ? RESULT : has_tex ? SAMPLE : GET_ALU;
			else if (handoff) begin
				if (!plain) phase <= REQUEST;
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
			SAMPLE: phase <= direct_out ? RESULT : GET_ALU;
			GET_ALU: phase <= EVALUATE;
			EVALUATE: phase <= aop == 18 ? REQUEST : RETIRE;
			RETIRE: phase <= last ? RESULT : IDLE;
			RESULT: if (out_ready) phase <= IDLE;
			default: phase <= IDLE;
		endcase
	end
endmodule
