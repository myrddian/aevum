// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_word_valid #(parameter bit PRIVATE_OPERANDS=0, MMU=0) (
	input logic [63:0] word,
	output logic valid
);
	wire [3:0] seq = word[63:60], alu = word[44:41];
	wire [2:0] cond = word[59:57], mem = word[13:11];
	wire [11:0] target = word[56:45];
	wire [1:0] l = word[40:39], kind = word[25:24], stack = word[15:14];
	wire [7:0] a = word[38:31], dest = word[23:16];
	wire [4:0] m = word[30:26], pos = word[9:5], width_m1 = word[4:0];
	wire space_write = kind == 2;
	wire rpush = space_write && dest == 21;
	wire deep_write = space_write && dest == 30;
	wire exchange = space_write && dest == 31;
	wire deep = l == 3 || deep_write || exchange;
	wire ctx_write = space_write && dest == 29;
	wire bus_user = mem != 0 || m == 26 || rpush;
	wire field_op = alu == 12 || alu == 13 || seq == 5;
	logic sequence_ok;
	always_comb begin
		case (seq)
			0: sequence_ok = cond == 0;
			1, 2: sequence_ok = 1;
			3, 4: sequence_ok = target == 0;
			5: sequence_ok = target < 1024 && width_m1 < 10 && alu != 12 && alu != 13 && mem == 0;
			6: sequence_ok = word == 64'h6000000000000000;
			7: sequence_ok = target < 256;
			8: sequence_ok = word == 64'h8000000040000000;
			default: sequence_ok = 0;
		endcase
	end
	wire ctx_ok = alu == 1 && l == 0 && mem == 0 && m != 26 && !rpush &&
		(ctx_write ? m != 30 && ((a >= 11 && a <= 14) || a == 17 || (MMU && (a==24 || a==25 || a==29))) :
		((a >= 11 && a <= (PRIVATE_OPERANDS ? 20 : 19)) || (MMU && a>=24 && a<=29)));
	assign valid = sequence_ok && cond <= 6 && kind <= 2 && mem <= 4 &&
		(kind != 0 || dest == 0) && (!space_write || dest <= 31) &&
		(!deep || ((a <= (PRIVATE_OPERANDS ? 63 : 62) || a == 255) && l != 0 && m != 30 && (a != 255 || m != 21) &&
			(!deep_write || stack != 1) && (!exchange || stack == 0))) &&
		((m != 30 && !ctx_write) || ctx_ok) &&
		(field_op ? ({1'b0,pos} + {1'b0,width_m1} < 32) : pos == 0 && width_m1 == 0) &&
		(mem == 0 || (m != 26 && !rpush)) && (!rpush || m != 26) &&
		(!bus_user || (seq != 5 && seq != 7 && m != 21)) &&
		(!space_write || (dest != 19 && dest != 23) || stack == 0);
endmodule
