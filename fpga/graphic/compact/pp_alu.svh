// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Predicate and register destinations are handled at retirement.
function automatic logic [31:0] alu_result(
	input logic [5:0] op,
	input logic [31:0] a, b, uni,
	input logic [9:0] x,
	input logic [11:0] y,
	input logic pred
);
	logic [31:0] product;
	logic less;
	begin
		less = $signed(a) < $signed(b);
		product = a[15:0] * b[15:0];
		case (op)
			1: alu_result = a + b;
			2: alu_result = a - b;
			3: alu_result = a & b;
			4: alu_result = a | b;
			5: alu_result = a ^ b;
			6: alu_result = a << b[4:0];
			7: alu_result = a >> b[4:0];
			8: alu_result = $signed(a) >>> b[4:0];
			9: alu_result = product;
			10: alu_result = less ? a : b;
			11: alu_result = less ? b : a;
			12: alu_result = pred ? a : b;
			13: alu_result = {31'd0, a == b};
			14: alu_result = {31'd0, less};
			15: alu_result = {31'd0, !less};
			16: alu_result = {31'd0, a != b};
			17: alu_result = (a == 0) ? 0 : a + {24'd0, b[3:0], 4'd0};
			19: alu_result = b;
			20: alu_result = uni;
			21: alu_result = {22'd0, x};
			22: alu_result = {20'd0, y};
			default: alu_result = 0;
		endcase
	end
endfunction
