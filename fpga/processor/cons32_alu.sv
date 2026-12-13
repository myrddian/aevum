// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_alu (
	input logic [3:0] op,
	input logic [31:0] l, m,
	input logic [4:0] position, width_minus_one,
	output logic [31:0] value,
	output logic [2:0] flags
);
	logic carry;
	wire [31:0] mask = 32'hffffffff >> (31 - width_minus_one);
	always_comb begin
		carry = 0;
		case (op)
			0: value = l;
			1: value = m;
			2: {carry, value} = {1'b0, l} + {1'b0, m};
			3: begin value = l - m; carry = l >= m; end
			4: value = l & m;
			5: value = l | m;
			6: value = l ^ m;
			7: value = ~l;
			8: value = l << m[4:0];
			9: value = l >> m[4:0];
			10: value = $signed(l) >>> m[4:0];
			11: value = l * m;
			12: value = (m >> position) & mask;
			13: value = (l & ~(mask << position)) | ((m & mask) << position);
			default: value = 0;
		endcase
		flags = {carry, value[31], value == 0};
	end
endmodule
