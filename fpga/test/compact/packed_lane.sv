// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Standalone timing harness only. Capture on each rising edge. No stall
// or reset. The first result is valid after the second rising edge.
module packed_lane #(
	parameter int FAMILY = 0
) (
	input logic clk,
	input logic [95:0] operands,
	input logic [6:0] control,
	output logic [31:0] result
);
	logic [31:0] a, b, c;
	logic [1:0] mode;
	logic signed_mode;
	logic [3:0] op;
	wire [31:0] combinational;
	always_ff @(posedge clk) begin
		{a,b,c} <= operands;
		{mode,signed_mode,op} <= control;
		result <= combinational;
	end
	packed_probe #(.FAMILY(FAMILY)) probe (
		.a, .b, .c, .mode, .signed_mode, .op, .result(combinational)
	);
endmodule
