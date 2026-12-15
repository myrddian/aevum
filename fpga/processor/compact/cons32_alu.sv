// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module cons32_alu (
	input logic [3:0] op,
	input logic [31:0] l, m,
	input logic [4:0] position, width_minus_one,
	output logic [31:0] value,
	output logic [2:0] flags
);
	// SUB reports no borrow. Complement only the low 32 bits.
	wire sub = op == 3;
	wire [32:0] sum = {1'b0,l} + {1'b0,m ^ {32{sub}}} + {32'd0,sub};

	// Reverse the wiring around a single right barrel for left shifts.
	function automatic logic [31:0] reverse_bits(input logic [31:0] x);
		for (int i=0; i<32; i++) reverse_bits[i] = x[31-i];
	endfunction
	wire field_op = op == 12 || op == 13;
	wire leftward = op == 8 || op == 13;
	wire [31:0] source = field_op ? m : l;
	wire [4:0] count = field_op ? position : m[4:0];
	wire signed [32:0] barrel = {op == 10 && l[31], leftward ? reverse_bits(source) : source};
	wire signed [32:0] shifted = barrel >>> count;
	wire [31:0] shifted_word = leftward ? reverse_bits(shifted[31:0]) : shifted[31:0];

	// Decode the inclusive ends of the field. No second shift of the data.
	wire [4:0] low_bit = op == 13 ? position : 5'd0;
	wire [5:0] high_bit = {1'b0,low_bit} + {1'b0,width_minus_one};
	wire [31:0] mask;
	genvar b;
	assign mask[0] = low_bit == 0;
	assign mask[31] = high_bit >= 31;
	generate for (b=1;b<31;b++) begin : field_bits
		assign mask[b] = low_bit <= b && high_bit >= b;
	end endgenerate
	wire signed [63:0] product = $signed(l) * $signed(m);
	always_comb begin
		case (op)
			0: value = l;
			1: value = m;
			2,3: value = sum[31:0];
			4: value = l & m;
			5: value = l | m;
			6: value = l ^ m;
			7: value = ~l;
			8,9,10: value = shifted_word;
			11: value = product[31:0];
			12: value = shifted_word & mask;
			13: value = (l & ~mask) | (shifted_word & mask);
			14: value = product[63:32];
			15: value = product[47:16];
			default: value = 0;
		endcase
		flags = {(op == 2 || op == 3) && sum[32], value[31], value == 0};
	end
endmodule
