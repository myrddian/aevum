// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// One outstanding word. Each completed write advances the shared word index.
module cons32_compact_seq (
	input logic clk, reset, advance, complete, bus_fault,
	input logic reg_read, reg_write,
	input logic [4:0] regno,
	input logic [31:0] reg_data, data_in,
	output wire event_irq,
	output wire [1:0] command,
	output wire [31:0] address,
	output wire [31:0] write_data,
	output logic [31:0] readback,
	output logic [2:0] refusal
);
	typedef enum logic [2:0] {OFF, HEADER, OPERAND, EXEC_DMA, WRITE_MOVE} phase_t;
	phase_t phase;
	localparam [3:0] IDLE=0, ACCEPTED=1, RUNNING=2, DONE=9, CANCELLED=10, FAILED=11;
	localparam [2:0] INVALID=1, ENDPOINT=3;
	logic [3:0] state;
	logic [2:0] error_code;
	logic [31:2] list_base, desc_base;
	logic [12:0] pc, list_count;
	logic [8:0] desc_count;
	localparam [3:0] OP_END=0, OP_MOVE=1, OP_COPY=3, OP_SIGNAL=5, OP_LOOP=6, OP_JUMP=7;
	logic [3:0] opcode;
	logic [27:0] argument;
	logic [15:0] remaining;
	logic [18:0] events;
	wire [7:0] descriptor = argument[7:0];
	wire [18:0] progress;
	logic [31:0] held_word;
	logic valid_copy;


	wire busy = phase != OFF;
	wire config_reg = regno <= 3;
	always_comb begin
		refusal = 0;
		if (reg_read && (regno == 9 || regno == 13)) refusal = 1;
		if (reg_write) begin
			if (config_reg && busy) refusal = 4;
			else if (regno == 9) case (reg_data)
				1: refusal = busy ? 3'd4 : list_count == 0 ? 3'd3 : 3'd0;
				2: refusal = 0;
				default: refusal = 3;
			endcase
			else if (!config_reg && regno != 13) refusal = 1;
		end
	end
	wire put = reg_write && refusal == 0;
	wire start = put && regno == 9 && reg_data == 1;
	wire stop = put && regno == 9 && reg_data == 2 && busy;
	wire accept = advance && !reset && !stop && complete && busy;
	wire clear_progress = reset || (advance && start);
	wire operand = accept && !bus_fault && phase == OPERAND;
	wire dispatch = operand && opcode == OP_COPY && valid_copy && (data_in & ~32'h300) == 0;
	logic fixed_source, fixed_destination;
	always_ff @(posedge clk) begin
		if (clear_progress || (advance && stop))
			{fixed_destination,fixed_source} <= 0;
		else if (dispatch)
			{fixed_destination,fixed_source} <= data_in[9:8];
	end
	wire move_write = phase == WRITE_MOVE;
	wire dma_active = phase == EXEC_DMA;
	wire read_payload, write_payload, last_write;
	wire [31:2] dma_base;
	wire [18:0] dma_offset;
	cons32_single_dma dma (.clk, .clear_progress, .dispatch, .step(accept && !bus_fault && dma_active),
		.rdata(data_in), .desc_base, .descriptor, .base_word(dma_base), .offset(dma_offset),
		.progress, .read_payload, .write_payload, .last_write);

	wire [31:2] base_word = dma_active ? dma_base : list_base;
	wire [12:0] next_pc = pc + 1'b1;
	wire fixed_word = (read_payload && fixed_source) || (write_payload && fixed_destination);
	wire [18:0] offset = dma_active ? (fixed_word ? 19'd0 : dma_offset) : {5'd0,pc,phase == OPERAND};
	wire [31:0] indexed_address = {base_word + {11'd0,offset},2'b00};
	assign address = move_write ? {4'hf,argument} : indexed_address;
	assign write_data = held_word;

	always_comb begin
		case (regno)
			0: readback = {list_base,2'b00};
			1: readback = {19'd0,list_count};
			2: readback = {desc_base,2'b00};
			3: readback = {23'd0,desc_count};
			9,13: readback = '1;
			12: readback = {13'd0,events};
			10: readback = {21'd0,error_code,4'd0,state};
			14: readback = {19'd0,pc};
			15: readback = {13'd0,progress};
			16: readback = error_code == ENDPOINT ? held_word : 0;
			default: readback = 0;
		endcase
	end

	always_ff @(posedge clk) begin
		if (reset) begin
			list_base <= 0;
			list_count <= 0;
			desc_base <= 0;
			desc_count <= 0;
		end else if (advance && put) case (regno)
			0: list_base <= reg_data[31:2];
			1: list_count <= reg_data[12:0];
			2: desc_base <= reg_data[31:2];
			3: desc_count <= reg_data[8:0];
			default: ;
		endcase
	end

	// A MOVE supplies its payload directly. COPY supplies it on a completed source read.
	always_ff @(posedge clk) begin
		if (accept) begin
			if (bus_fault) held_word <= address;
			else if ((dma_active && read_payload) || (operand && opcode == OP_MOVE)) held_word <= data_in;
			else if (phase == HEADER) begin
				opcode <= data_in[31:28];
				argument <= data_in[27:0];
				valid_copy <= data_in[27:0] < {19'd0,desc_count};
			end
		end
	end

	wire [15:0] passes = remaining == 0 ? argument[15:0] : remaining;
	wire branch = opcode == OP_JUMP || (opcode == OP_LOOP && passes != 1);
	wire local_step = operand && (opcode == OP_SIGNAL || opcode == OP_LOOP || opcode == OP_JUMP);
	wire retired = local_step || (accept && !bus_fault && (move_write || (dma_active && last_write)));
	wire [12:0] target_pc = local_step && branch ? data_in[12:0] : next_pc;
	wire done = operand && opcode == OP_END;
	wire invalid = operand && !done && !dispatch && !local_step && opcode != OP_MOVE;
	wire fault = accept && bus_fault;
	wire failed = fault || invalid || (retired && target_pc >= list_count);
	assign command = !busy ? 2'd0 : move_write || (dma_active && write_payload) ? 2'd2 : 2'd1;
	assign event_irq = done || failed || (advance && stop) || (operand && opcode == OP_SIGNAL);

	// Software admits one counted loop at a time and checks pair targets.
	always_ff @(posedge clk) begin
		if (clear_progress) begin
			remaining <= 0;
			events <= 0;
		end else if (advance) begin
			if (operand && opcode == OP_LOOP) remaining <= passes - 1'b1;
			if (put && regno == 13) events <= events & ~reg_data[18:0];
			if (operand && opcode == OP_SIGNAL) events[{1'b0,argument[3:0]}] <= 1;
			if (done) events[16] <= 1;
			if (failed) events[17] <= 1;
			if (stop) events[18] <= 1;
		end
	end

	always_ff @(posedge clk) begin
		if (clear_progress) begin
			phase <= reset ? OFF : HEADER;
			state <= reset ? IDLE : ACCEPTED;
			pc <= 0;
			error_code <= 0;
		end else if (advance) begin
			if (retired) pc <= target_pc;
			if (stop || failed || done) begin
				phase <= OFF;
				state <= stop ? CANCELLED : failed ? FAILED : DONE;
				error_code <= fault ? ENDPOINT : failed ? INVALID : 3'd0;
			end else if (retired) begin
				phase <= HEADER;
				state <= RUNNING;
			end else if (dispatch) phase <= EXEC_DMA;
			else if (operand) phase <= WRITE_MOVE;
			else if (accept && phase == HEADER) begin
				state <= RUNNING;
				phase <= OPERAND;
			end
		end
	end
endmodule
