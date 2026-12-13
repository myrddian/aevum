// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_context (
	input logic clk, reset, retire, ctx_write, read_clock_lo,
	input logic explicit_reply, refused, store, vector_memory, fetch_memory_fault,
	input logic [7:0] selector, reason,
	input logic [31:0] value, address, ir_address, fetch_fault_address, fetch_fault_pc,
	input logic [63:0] clocks,
	output logic [31:0] ctx_value, fault_count, fault_first, fault_kind, fault_reply, fault_cause,
	output logic [31:0] fault_address, fault_pc, clock_high_latch,
	output logic fault_control
);
	wire [31:0] refusal_kind = {23'd0,store,reason};
	always_comb begin
		case (selector)
			11: ctx_value = fault_count;
			12: ctx_value = fault_first;
			13: ctx_value = fault_kind;
			14: ctx_value = {31'b0,fault_control};
			15: ctx_value = clocks[31:0];
			16, 17: ctx_value = clock_high_latch;
			18: ctx_value = fault_reply;
			19: ctx_value = fault_cause;
			default: ctx_value = 0;
		endcase
	end
	always_ff @(posedge clk) begin
		if (reset) begin
			fault_count <= 0;
			fault_first <= 0;
			fault_kind <= 0;
			fault_control <= 1;
			fault_reply <= 0;
			clock_high_latch <= 0;
		end else begin
			if (explicit_reply) fault_reply <= refused ? refusal_kind : 0;
			if (refused) begin
				if (fault_count == 0) begin
					fault_first <= address;
					fault_kind <= refusal_kind;
				end
				if (!(&fault_count)) fault_count <= fault_count + 1'b1;
			end
			if (retire && read_clock_lo) clock_high_latch <= clocks[63:32];
			if (retire && ctx_write) begin
				case (selector)
					11: begin
						fault_count <= value;
						if (value == 0) begin
							fault_first <= 0;
							fault_kind <= 0;
						end
					end
					12: fault_first <= value;
					13: fault_kind <= value;
					14: fault_control <= value[0];
					17: clock_high_latch <= value;
					default: ;
				endcase
			end
		end
	end
	always_ff @(posedge clk) begin
		if (reset) begin
			fault_address <= 0;
			fault_pc <= 0;
			fault_cause <= 0;
		end else if (fetch_memory_fault || vector_memory) begin
			fault_address <= fetch_memory_fault ? fetch_fault_address : address;
			fault_pc <= fetch_memory_fault ? fetch_fault_pc : ir_address;
			fault_cause <= !fetch_memory_fault && refused ? refusal_kind : 0;
		end
	end
endmodule
