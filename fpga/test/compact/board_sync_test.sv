// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns/1ps
module board_sync_test;
	bit cpu_clk, clk_50, reset_request, user_active, disk_active;
	always #31.25 cpu_clk = !cpu_clk;
	always #10 clk_50 = !clk_50;
	wire board_reset, user_led, disk_led;
	cons32_board_sync dut(.*);

	time last_cpu;
	always @(posedge cpu_clk) last_cpu = $time;
	always @(board_reset) if ($time != 0) assert(last_cpu == $time);

	// Check every observed sample, including simultaneous clock edges.
	logic [1:0] source = 0, meta = 0, expected = 0;
	always @(posedge cpu_clk) source <= {user_active,disk_active};
	always @(posedge clk_50) begin
		meta <= source;
		expected <= meta;
	end
	always @(negedge clk_50) assert({user_led,disk_led} == expected);

	task automatic pulse(input realtime offset, width);
		@(posedge cpu_clk);
		#(offset);
		assert(!board_reset);
		reset_request = 1;
		#(width);
		reset_request = 0;
		repeat(2) @(negedge cpu_clk);
		if (!board_reset) @(negedge cpu_clk);
		assert(board_reset);
		repeat(5) @(negedge cpu_clk);
		assert(!board_reset);
	endtask

	initial begin
		repeat(5) @(negedge cpu_clk);
		assert(!board_reset);
		for (int i=0;i<125;i++) begin
			{user_active,disk_active} = i[1:0];
			pulse(0.125 + i*0.5,40.0);
			assert({user_led,disk_led} == i[1:0]);
		end
		pulse(13.0, 250.0);
		$display("PASS 125 sub-cycle host resets, long reset and independent board LED crossings");
		$finish;
	end
	initial #200000 $fatal(1, "timeout");
endmodule
