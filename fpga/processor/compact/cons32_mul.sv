// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Single held result. The microsequencer consumes the selected product slice.
module cons32_mul (
	input logic clk, clear, start,
	input logic [31:0] l, m,
	output logic valid,
	output wire signed [63:0] product
);
	logic signed [31:0] left, right;
	always_ff @(posedge clk) begin
		if (clear) valid <= 0;
		else if (start && !valid) begin
			left <= l;
			right <= m;
			valid <= 1;
		end
	end
	assign product = left * right;
endmodule
