// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Two registered stages. The signed product is shared by all slices.
module cons32_split_mul (
	input wire clk, clear, start,
	input wire [1:0] tag, mode,
	input wire [31:0] x, y,
	output logic done,
	output logic [1:0] result_tag,
	output wire [31:0] value
);
	logic valid;
	logic signed [31:0] a, b;
	logic signed [63:0] product;
	logic [1:0] saved_tag, select_mode, slice;
	assign value=slice==0 ? product[31:0] : slice==1 ? product[63:32] : product[47:16];

	always_ff @(posedge clk) begin
		valid<=start && !clear;
		done<=valid && !clear;
		if (start) begin
			a<=x;
			b<=y;
			saved_tag<=tag;
			select_mode<=mode;
		end
		if (valid) begin
			product<=a*b;
			result_tag<=saved_tag;
			slice<=select_mode;
		end
	end
endmodule
