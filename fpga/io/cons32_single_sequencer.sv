// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// One outstanding word. Each completed write advances the shared word index.
module cons32_single_sequencer #(parameter bit WITH_WAIT = 1) (
	input logic clk, reset, advance, complete, bus_fault,
	input logic reg_read, reg_write,
	input logic [4:0] regno,
	input logic [31:0] data_in, next_edge,
	output wire urgent, timed,
	output wire [1:0] command,
	output wire [31:0] address,
	output wire [31:0] write_data,
	output logic [31:0] readback,
	output logic [2:0] refusal
);
	typedef enum logic [2:0] {OFF, HEADER, OPERAND, EXEC_DMA, WRITE_MOVE, SLEEP, PREPARED, TIMED_WRITE} phase_t;
	phase_t phase;
	localparam [3:0] IDLE=0, ACCEPTED=1, RUNNING=2, DONE=9, CANCELLED=10, FAILED=11;
	localparam [3:0] WAITING=3, ARMED=4;
	localparam [2:0] INVALID=1, ENDPOINT=3, LATE=4;
	logic [3:0] state;
	logic [2:0] error_code;
	logic [31:2] list_base, desc_base;
	logic [12:0] pc, list_count;
	logic [8:0] desc_count;
	localparam [3:0] OP_END=0, OP_MOVE=1, OP_WAIT=2, OP_COPY=3, OP_SIGNAL=5, OP_LOOP=6, OP_JUMP=7;
	logic [3:0] opcode;
	logic [27:0] argument;
	logic [15:0] remaining;
	logic [18:0] events;
	wire [7:0] descriptor = argument[7:0];
	wire [18:0] progress;
	logic [31:0] held_word;
	logic valid_copy;
	logic [31:0] deadline;
	logic timed_wait, urgent_move;

	wire busy = phase != OFF;
	wire config_reg = regno <= 3;
	always_comb begin
		refusal = 0;
		if (reg_read && (regno == 9 || regno == 13)) refusal = 1;
		if (reg_write) begin
			if (config_reg && busy) refusal = 4;
			else if (regno == 9) case (data_in)
				1: refusal = busy ? 3'd4 : list_count == 0 ? 3'd3 : 3'd0;
				2: refusal = 0;
				default: refusal = 3;
			endcase
			else if (!config_reg && regno != 13) refusal = 1;
		end
	end
	wire put = reg_write && refusal == 0;
	wire start = put && regno == 9 && data_in == 1;
	wire stop = put && regno == 9 && data_in == 2 && busy;
	wire accept = advance && !reset && !stop && complete && busy;
	wire clear_progress = reset || (advance && start);
	wire lookahead = WITH_WAIT && state == WAITING && (phase == HEADER || phase == OPERAND);
	wire fetched = accept && !bus_fault && phase == OPERAND;
	wire prepared = WITH_WAIT && phase == PREPARED;
	wire operand = (fetched && !lookahead) || (prepared && advance && !stop && !reset);
	wire [31:0] value = prepared ? held_word : data_in;
	wire dispatch = operand && opcode == OP_COPY && valid_copy && value == 0;
	wire begin_wait = WITH_WAIT && operand && opcode == OP_WAIT && (argument == 0 || argument == 5);
	wire arm = fetched && lookahead;
	wire [31:0] distance = deadline - next_edge;
	wire reached = distance == 0;
	wire late = arm && (distance[31] || (timed_wait && reached));
	wire waiting_now = WITH_WAIT && (arm || phase == SLEEP);
	wire wake = waiting_now && advance && !stop && reached && !timed_wait;
	wire signal_now = wake && opcode == OP_SIGNAL;
	wire issue_timed = WITH_WAIT && phase == SLEEP && timed_wait && reached;
	wire move_write = phase == WRITE_MOVE || phase == TIMED_WRITE || issue_timed;
	assign timed = WITH_WAIT && !stop && (issue_timed || phase == TIMED_WRITE);
	assign urgent = WITH_WAIT && !stop && phase == WRITE_MOVE && urgent_move;
	wire dma_active = phase == EXEC_DMA;
	wire read_payload, write_payload, last_write;
	wire [31:2] dma_base;
	wire [18:0] dma_offset;
	cons32_single_dma dma (.burst(),.burst_dst(),.clk, .clear_progress, .dispatch,
		.step(accept && !bus_fault && dma_active),
		.rdata(data_in), .desc_base, .descriptor, .base_word(dma_base), .offset(dma_offset),
		.progress, .read_payload, .write_payload, .last_write);

	wire [31:2] base_word = dma_active ? dma_base : list_base;
	wire [12:0] next_pc = pc + 1'b1;
	wire [12:0] fetch_pc = lookahead ? next_pc : pc;
	wire [18:0] offset = dma_active ? dma_offset : {5'd0,fetch_pc,phase == OPERAND};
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
			0: list_base <= data_in[31:2];
			1: list_count <= data_in[12:0];
			2: desc_base <= data_in[31:2];
			3: desc_count <= data_in[8:0];
			default: ;
		endcase
	end

	// A MOVE supplies its payload directly. COPY supplies it on a completed source read.
	always_ff @(posedge clk) begin
		if (accept) begin
			if (bus_fault) held_word <= address;
			else if ((dma_active && read_payload) || (fetched && (lookahead || opcode == OP_MOVE))) held_word <= data_in;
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
	wire [12:0] target_pc = local_step && branch ? value[12:0] :
	                        phase == TIMED_WRITE ? pc + 2'd2 : next_pc;
	wire done = operand && opcode == OP_END;
	wire invalid = (arm && timed_wait && opcode != OP_MOVE) ||
	               (operand && !done && !dispatch && !local_step && !begin_wait && opcode != OP_MOVE);
	wire fault = accept && bus_fault;
	wire failed = fault || late || invalid || (retired && target_pc >= list_count);

	// A prepared command can request its next read on the same edge that it decodes.
	wire idle = !busy || (phase == SLEEP && !issue_timed) || (prepared && (done || invalid));
	assign command = idle ? 2'd0 : move_write || (dma_active && write_payload) ? 2'd2 : 2'd1;

	// WAIT borrows the normal pair fetch and word latch. Only the target edge survives separately.
	always_ff @(posedge clk) begin
		if (wake || operand) urgent_move <= wake;
		if (begin_wait) begin
			deadline <= value;
			timed_wait <= argument == 5;
		end
	end

	// Software admits one counted loop at a time and checks pair targets.
	always_ff @(posedge clk) begin
		if (clear_progress) begin
			remaining <= 0;
			events <= 0;
		end else if (advance) begin
			if (operand && opcode == OP_LOOP) remaining <= passes - 1'b1;
			if (put && regno == 13) events <= events & ~data_in[18:0];
			if (signal_now || (operand && opcode == OP_SIGNAL)) events[argument[3:0]] <= 1;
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
				error_code <= fault ? ENDPOINT : late ? LATE : failed ? INVALID : 3'd0;
			end else if (retired) begin
				phase <= HEADER;
				state <= RUNNING;
			end else if (wake) begin
				pc <= signal_now ? pc + 2'd2 : next_pc;
				state <= RUNNING;
				phase <= signal_now ? HEADER : opcode == OP_MOVE ? WRITE_MOVE : PREPARED;
			end else if (issue_timed) phase <= TIMED_WRITE;
			else if (arm) begin
				phase <= SLEEP;
				state <= timed_wait || opcode == OP_SIGNAL ? ARMED : WAITING;
			end else if (begin_wait) begin
				phase <= HEADER;
				state <= WAITING;
			end else if (dispatch) phase <= EXEC_DMA;
			else if (operand) phase <= WRITE_MOVE;
			else if (accept && phase == HEADER) begin
				if (!lookahead) state <= RUNNING;
				phase <= OPERAND;
			end
		end
	end
endmodule
