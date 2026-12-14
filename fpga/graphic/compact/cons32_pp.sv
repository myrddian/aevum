// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Single-group PP. The CP keeps the address of the destination until out_ready.
module cons32_pp #(
	parameter bit WITH_SAMPLER = 1,
	parameter bit COMPACT = 1
) (
	input logic clk, reset,
	input logic cfg_we,
	input logic [6:0] cfg_addr,
	input logic [31:0] cfg_data,
	input logic start,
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
		IDLE, LOAD, DECODE, GET_ALU, EVALUATE, RETIRE, RESULT,
		SEED, MULTIPLY, ACCUM, SPREAD, NORMALIZE, DIV_INIT, DIV_STEP, DIV_END,
		ADDRESS, TEX_ADDR, SPR_ADDR, MAP_ADDR, TILE_ADDR, REQUEST, RESPONSE, SAMPLE
	} phase_t;
	phase_t phase;
	localparam logic [1:0] INPUT_BYTE = 0, MAP_WORD = 1, REMAP_BYTE = 2;
	localparam logic [3:0] TEX = 1, TILE = 2, SPR = 3, DST = 4;
	logic [31:0] uniforms [0:27];
	logic [31:0] shape [0:7], layout_word [0:7];
	logic [31:0] code_f [0:15], code_a [0:15];
	logic [31:0] fetch, alu, original, selected_uniform;
	logic [3:0] pc, final_pc, mask, predicate;
	logic [7:0] gx;
	logic [11:0] gy;
	wire [3:0] fop = fetch[31:28];
	wire [1:0] mode = fetch[24:23];
	wire [2:0] binding_s = fetch[22:20];
	wire [5:0] aop = alu[31:26];
	wire launch = idle && start && !cfg_we;
	wire [2:0] ra = phase == DECODE ? fetch[16:14] : alu[22:20];
	wire [2:0] rb = phase == DECODE ? fetch[13:11] : alu[18:16];
	// Configuration and execution cannot overlap, so no read/write bypass is needed.
	(* ramstyle = "M10K, no_rw_check" *) logic [31:0] uniform_lut [0:31];
	logic [4:0] uniform_index;
	logic [7:0] written;
	wire store_fetch = (phase == DECODE && fop == DST) || phase == SAMPLE;
	wire store_alu = phase == RETIRE && aop != 0 && aop != 23 && !(aop >= 13 && aop <= 16);
	wire [2:0] wr = store_fetch ? fetch[27:25] : alu[25:23];
	always_ff @(posedge clk) begin
		if (launch)
			written <= 0;
		else if (store_fetch || store_alu)
			written[wr] <= 1;
	end
	logic [31:0] arg_a [0:3], arg_b [0:3], value [0:3];
	logic [7:0] sample_byte [0:3];
	logic [3:0] present;
	logic [63:0] reply;
	wire accepted_reply = phase == RESPONSE && rsp_valid;
	wire fail = accepted_reply && rsp_fault;

	assign idle = phase == IDLE;
	assign req_valid = phase == REQUEST && |req_mask;
	assign out_valid = phase == RESULT;

	always_ff @(posedge clk) begin
		if (!reset && idle && cfg_we) begin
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
			pc <= 0;
		end else if (phase == RETIRE)
			pc <= pc + 1'b1;
		if (phase == LOAD) begin
			fetch <= code_f[pc];
			alu <= code_a[pc];
		end
		// Separate the uniform RAM address from the synchronous program RAM output.
		if (phase == DECODE)
			uniform_index <= alu[4:0];
		if (phase == GET_ALU)
			selected_uniform <= COMPACT ? uniform_lut[uniform_index] : uniforms[alu[4:0]];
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
	wire direct_out = phase == SAMPLE && pc == final_pc && aop == 23 &&
		alu[22:20] == fetch[27:25];
	genvar i;
	generate
	if (WITH_SAMPLER) begin : sampler_path
		`include "pp_sampler.svh"
	end else begin : alu_diagnostic
		// Physically omit address and texel work in the area control.
		assign slow_wrap = 0;
		assign reuse_seed = 0;
		assign axis_y = 0;
		assign remaining = 0;
		assign term = 0;
		assign req_kind = REMAP_BYTE;
		assign req_slot = {1'b0, alu[1:0]};
		assign req_mask = mask;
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
		wire [31:0] fetch_data = {24'd0, phase == SAMPLE ? sample_byte[k] : original[k*8+:8]};
		wire [31:0] alu_data = aop == 18 ? {24'd0, present[k] ? reply[k*16+:8] : 8'd0} : value[k];
		wire [31:0] wr_data = store_fetch ? fetch_data : alu_data;
		if (COMPACT) begin : local_ram
			// Replicate a shallow RAM to obtain two reads. No read during a useful write.
			(* ramstyle = "MLAB, no_rw_check" *) logic [31:0] port_a [0:7], port_b [0:7];
			logic [31:0] qa, qb;
			logic valid_a, valid_b, use_imm;
			always_ff @(posedge clk) begin
				if (store_fetch || store_alu) begin
					port_a[wr] <= wr_data;
					port_b[wr] <= wr_data;
				end
				if (phase == DECODE || phase == GET_ALU) begin
					qa <= port_a[ra];
					qb <= port_b[rb];
					valid_a <= written[ra];
					valid_b <= written[rb];
					use_imm <= phase == GET_ALU && alu[19];
				end
			end
			assign arg_a[k] = valid_a ? qa : 32'd0;
			assign arg_b[k] = use_imm ? {16'd0, alu[15:0]} : (valid_b ? qb : 32'd0);
		end else begin : local_ff
			logic [31:0] regs [0:7];
			always_ff @(posedge clk) begin
				if (launch) begin
					for (int r = 0; r < 8; r++)
						regs[r] <= 0;
				end else if (store_fetch || store_alu)
					regs[wr] <= wr_data;
				if (phase == DECODE || phase == GET_ALU) begin
					arg_a[k] <= regs[ra];
					arg_b[k] <= (phase == GET_ALU && alu[19]) ? {16'd0, alu[15:0]} : regs[rb];
				end
			end
		end
		always_ff @(posedge clk) begin
			if (phase == EVALUATE)
				value[k] <= alu_result(aop, arg_a[k], arg_b[k], selected_uniform,
					{gx, k[1:0]}, gy, predicate[k]);
			if (launch) begin
				predicate[k] <= 1;
				out_data[k*8+:8] <= dst[k*8+:8];
			end else if (direct_out && predicate[k] && mask[k])
				out_data[k*8+:8] <= sample_byte[k];
			else if (phase == RETIRE) begin
				if (aop >= 13 && aop <= 16)
					predicate[k] <= value[k][0];
				if (aop == 23 && predicate[k] && mask[k])
					out_data[k*8+:8] <= arg_a[k][7:0];
			end
		end
	end
	endgenerate

	always_ff @(posedge clk) begin
		if (reset || launch || fail) begin
			out_mask <= 0;
			out_fault <= fail && !reset;
		end else if ((phase == RETIRE && aop == 23) || direct_out)
			out_mask <= out_mask | (predicate & mask);
	end

	always_ff @(posedge clk) begin
		if (reset)
			phase <= IDLE;
		else case (phase)
			IDLE: if (launch) phase <= LOAD;
			LOAD: phase <= DECODE;
			DECODE: begin
				if (!WITH_SAMPLER || fop == 0 || fop == DST)
					phase <= GET_ALU;
				else if (reuse_seed)
					phase <= SPREAD;
				else
					phase <= SEED;
			end
			SEED: phase <= mode == 1 ? MULTIPLY : NORMALIZE;
			MULTIPLY: phase <= ACCUM;
			ACCUM: phase <= term == 3 ? SPREAD : MULTIPLY;
			SPREAD: phase <= NORMALIZE;
			NORMALIZE: phase <= slow_wrap ? DIV_INIT : ADDRESS;
			DIV_INIT: phase <= DIV_STEP;
			DIV_STEP: if (remaining == 1) phase <= DIV_END;
			DIV_END: phase <= axis_y ? ADDRESS : DIV_INIT;
			ADDRESS: phase <= fop == TEX ? TEX_ADDR : (fop == SPR ? SPR_ADDR : MAP_ADDR);
			TEX_ADDR, SPR_ADDR, MAP_ADDR, TILE_ADDR: phase <= REQUEST;
			REQUEST: begin
				if (req_mask == 0)
					phase <= req_kind == REMAP_BYTE ? RETIRE : SAMPLE;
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
			RETIRE: phase <= pc == final_pc ? RESULT : LOAD;
			RESULT: if (out_ready) phase <= IDLE;
			default: phase <= IDLE;
		endcase
	end
endmodule
