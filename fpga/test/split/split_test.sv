// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Verification only. These taps are absent from the execution interface.
module split_test (
	input wire clk, reset, flush,
	input wire in_valid,
	output wire in_ready,
	input wire [4:0] op,
	input wire [5:0] lhs, rhs, dst,
	input wire [31:0] imm,
	output wire out_valid,
	input wire out_ready,
	output wire [5:0] out_dst,
	output wire [31:0] out_value,
	output wire [2:0] out_flags,
	output wire [3:0] out_fault,
	output wire empty,
	output wire launch, short_done, mul_done, div_done,
	output wire [5:0] launch_dst
);
	cons32_split_exec dut (.live(7'd0),.tos(32'd0),.nos(32'd0),.*);
	assign launch=dut.launch;
	assign launch_dst=dut.d.dst;
	assign short_done=launch && !dut.divop && !dut.mul;
	assign mul_done=dut.mul_done && !dut.clear;
	assign div_done=dut.div_done && !dut.clear;
	always @(posedge clk) if (!dut.clear) begin
		assert (!(mul_done && div_done && dut.mul_tag==dut.div_tag));
		assert (!(launch && mul_done && dut.tail==dut.mul_tag));
		assert (!(launch && div_done && dut.tail==dut.div_tag));
		assert (!dut.blocked || !launch);
		assert (dut.count<=4);
		for (int i=0;i<4;i++)
			for (int j=0;j<i;j++)
				assert (!dut.newest[i] || !dut.newest[j] || dut.dest[i]!=dut.dest[j]);
	end
endmodule
