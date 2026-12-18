// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module pp_port_test;
	import v2_review_pkg::*;
	bit clk, reset = 1, stop, config_window, consume;
	always #5 clk = !clk;
	issue_fwd_t issue, head;
	logic [7:0] decode;
	wire [7:0] decoded;
	wire credit;
	pp_issue_port rx (.*);

	task automatic step;
		@(posedge clk);
		@(negedge clk);
	endtask

	task automatic offer(input int id);
		issue = {1'b1,2'd1,42'(id)};
		decode = 8'(id ^ 8'hac);
		#1;
	endtask

	task automatic expect_head(input int id);
		assert(head.valid && head.op == 1 && head.payload == id);
		assert(decoded == 8'(id ^ 8'hac));
	endtask

	task automatic groups;
		offer(1);
		assert(credit && !head.valid);
		step();
		offer(2);
		assert(credit);
		expect_head(1);
		step();
		offer(3);
		repeat (4) begin
			expect_head(1);
			assert(!credit);
			step();
		end
		consume = 1;
		#1;
		assert(!credit);
		step();
		expect_head(2);
		assert(credit);
		for (int i = 3; i <= 512; i++) begin
			offer(i);
			expect_head(i-1);
			assert(credit);
			step();
		end
		expect_head(512);
		issue = '0;
		step();
		assert(!head.valid);
		consume = 0;
	endtask

	task automatic configure;
		issue = {1'b1,2'd0,42'd55};
		step();
		assert(!head.valid && !credit);
		config_window = 1;
		step();
		assert(head == issue && !credit);
		consume = 1;
		step();
		assert(credit && !head.valid);
		consume = 0;
		step();
		assert(!credit && !head.valid);
		issue = {1'b1,2'd3,42'd66};
		step();
		assert(!credit && !head.valid);
	endtask

	initial begin
		issue = '0;
		step();
		reset = 0;
		groups();
		configure();
		offer(8);
		step();
		offer(9);
		step();
		stop = 1;
		step();
		stop = 0;
		repeat (4) begin
			step();
			assert(!head.valid && !credit);
		end
		reset = 1;
		step();
		reset = 0;
		step();
		expect_head(9);
		$display("PASS registered PP credit, stalls, FIFO order, CONFIG acknowledgement, BLIT exclusion and fault reset");
		$finish;
	end
endmodule
