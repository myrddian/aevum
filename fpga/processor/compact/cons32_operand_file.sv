// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// The output registers are names for live operands, never physical RAM addresses.
// The top has a dedicated register so XCH requires only one backing write.
(* altera_attribute = "-name ALLOW_ANY_RAM_SIZE_FOR_RECOGNITION ON" *)
module cons32_operand_file (
	input logic clk, reset, retire,
	input logic [1:0] operation, read_need,
	input logic indexed,
	input logic [31:0] depth,
	input logic [2:0] destination,
	input logic [31:0] value,
	output logic [31:0] tos, nos, deep_value,
	output logic [6:0] live,
	output logic [1:0] fault
);
	localparam [2:0] TOP=1, SECOND=2, DEEP=3, XCH=4;
	wire push = operation == 1;
	wire [1:0] pops = operation == 3 ? 2'd2 : operation == 2 ? 2'd1 : 2'd0;
	wire [2:0] dst_need = destination == TOP ? 3'd1 : destination == SECOND ? 3'd2 : 3'd0;
	wire [2:0] write_need = dst_need == 0 ? 3'd0 : dst_need + {1'b0,pops} - {2'b0,push};
	wire invalid = live < {5'b0,read_need} || live < {5'b0,pops} || live < {4'b0,write_need} ||
		(indexed && depth >= {25'd0,live});
	assign fault = invalid ? 2'd1 : push && live == 64 ? 2'd2 : 2'd0;

	logic [5:0] head;
	logic [31:0] top;
	wire [5:0] after_pop = head + {4'd0,pops};
	wire [5:0] slot = head + depth[5:0];
	// Three concurrent reads share one write. The head slot lives in top.
	wire [31:0] second, deep, popped;
	assign tos = live == 0 ? 0 : top;
	assign nos = live < 2 ? 0 : second;
	// Live depth alone controls read visibility. Operation and destination
	// checks still suppress retirement, independently of the RAM output.
	assign deep_value = !indexed || depth >= {25'd0,live} ? 0 : depth == 0 ? tos : deep;

	wire write_slot = push || destination == SECOND || destination == DEEP || destination == XCH;
	wire [5:0] write_addr = push ? head : destination == SECOND ? after_pop + 6'd1 : slot;
	wire [31:0] write_data = (push && destination != SECOND) || destination == XCH ? tos : value;
	wire replace_top = destination == TOP || destination == XCH ||
		(destination == DEEP && slot == after_pop);
	wire [31:0] next_top = replace_top ? value : push ? 0 :
		pops != 0 ? popped : top;
	wire commit = retire && !reset && fault == 0;
	wire enable = commit && write_slot;
	cons32_operand_port next_word (.clk,.enable,.write_addr,.write_data,
		.read_addr(head + 6'd1),.read_data(second));
	cons32_operand_port indexed_word (.clk,.enable,.write_addr,.write_data,
		.read_addr(slot),.read_data(deep));
	cons32_operand_port pop_word (.clk,.enable,.write_addr,.write_data,
		.read_addr(after_pop),.read_data(popped));

	always_ff @(posedge clk) begin
		if (reset) begin
			head <= 0;
			live <= 0;
			top <= 0;
		end else if (commit) begin
			head <= push ? head - 6'd1 : after_pop;
			live <= push ? live + 7'd1 : live - {5'd0,pops};
			top <= next_top;
		end
	end
endmodule

// One asynchronous read per MLAB copy. Only live words can be exposed by the owner.
(* altera_attribute = "-name ALLOW_ANY_RAM_SIZE_FOR_RECOGNITION ON" *)
module cons32_operand_port (
	input wire clk, enable,
	input wire [5:0] read_addr, write_addr,
	input wire [31:0] write_data,
	output wire [31:0] read_data
);
	(* ramstyle="MLAB, no_rw_check" *) logic [31:0] words[0:63];
	always_ff @(posedge clk) begin
		if (enable) words[write_addr] <= write_data;
	end
	assign read_data = words[read_addr];
endmodule
