// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module packed_test;
	logic [31:0] a, b, c, result, expected;
	logic [1:0] mode;
	logic signed_mode;
	logic [3:0] op;
	int fd, checked;
	packed_probe dut (.*);
	initial begin
		logic [31:0] lhs, rhs, acc;
		logic [1:0] width_code;
		logic sign_bit;
		logic [3:0] operation;
		fd = $fopen("vectors", "r");
		assert(fd != 0);
		while ($fscanf(fd, "%h %h %h %h %h %h %h", width_code, sign_bit, operation,
			lhs, rhs, acc, expected) == 7) begin
			{mode,signed_mode,op,a,b,c} = {width_code,sign_bit,operation,lhs,rhs,acc};
			#1;
			assert(result == expected)
				else $fatal(1, "vector %0d op %0d mode %0d %h %h %h got %h want %h",
					checked, op, mode, a, b, c, result, expected);
			checked++;
		end
		$fclose(fd);
		assert(checked == 92160);
		$display("PASS packed candidate %0d vectors", checked);
		$finish;
	end
endmodule
