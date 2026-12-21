// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Check the same viewport at the MiSTer DDR pins, with the real arbiter,
// protection port, write invalidations and an independent video reader.
module copy_bus_test;
	import v2_review_pkg::*;
	bit clk, reset=1;
	always #5 clk=!clk;
	issue_fwd_t issue_fwd;
	copy_fwd_t copy_fwd;
	local_copy_fwd_t local_copy_fwd;
	local_copy_rev_t local_copy_rev;
	read_data_fwd_t read_data_fwd;
	video_fwd_t video_fwd;
	video_rev_t video_rev;
	fill_fwd_t fill_fwd;
	fill_rev_t fill_rev;
	transfer_fwd_t transfer_fwd;
	transfer_rev_t transfer_rev;
	draining_fwd_t draining_fwd;
	wire draining_rev_take, draining_rev_visible, draining_rev_fault;
	cache_fwd_t cache_fwd;
	protection_fwd_t protection_fwd;
	protection_rev_t protection_rev;
	backend_fwd_t backend_fwd;
	backend_rev_t backend_rev;
	startup_fwd_t startup_fwd;
	ddram_fwd_t ddram_fwd;
	ddram_rev_t ddram_rev;
	vr_blitter blitter (.*);
	vr_fabric fabric (.*);
	vr_ddr_bridge #(.CLEAR_LAST(3)) bridge (.*);

	localparam int BASE='h30000000, TARGET='h80000+56*640, VIDEO='h200000;
	int cycles, reads, writes, invalidations, competing, addr, pending, latency, origin;
	bit stress, request_video;
	assign video_fwd={request_video,2'd0,17'(VIDEO>>7),64'd0};
	assign local_copy_rev='0;
	assign fill_fwd='0;
	assign protection_rev.allow=!stress || cycles%11!=3;
	assign ddram_rev.DDRAM_BUSY=stress && cycles%7<2;
	assign ddram_rev.DDRAM_DOUT_READY=pending!=0 && !latency && (!stress || cycles%9!=0);
	function automatic logic [7:0] sample_byte(input int offset);
		return 8'(offset*19 + (offset>>8)*53);
	endfunction
	for (genvar k=0;k<8;k++)
		assign ddram_rev.DDRAM_DOUT[k*8+:8]=sample_byte(addr+k);

	task automatic check_write;
		int expected;
		assert(ddram_fwd.DDRAM_BURSTCNT==1 && ddram_fwd.DDRAM_BE==255);
		assert(ddram_fwd.DDRAM_ADDR==(BASE+TARGET)/8+writes);
		expected=origin+(writes/80)*960+(writes%80)*8;
		for(int i=0;i<8;i++)
			assert(ddram_fwd.DDRAM_DIN[8*i+:8]==sample_byte(expected+i));
		writes++;
	endtask

	always @(posedge clk) begin
		cycles++;
		if (video_rev.take) request_video<=0;
		else if (stress && cycles%79==0) request_video<=1;
		assert(!local_copy_fwd.valid && !video_rev.fault);
		assert(!(ddram_rev.DDRAM_BUSY && (ddram_fwd.DDRAM_RD || ddram_fwd.DDRAM_WE)));
		if (ddram_fwd.DDRAM_RD) begin
			assert(!pending && ddram_fwd.DDRAM_BURSTCNT==16);
			assert(ddram_fwd.DDRAM_ADDR[3:0]==0);
			addr<=ddram_fwd.DDRAM_ADDR*8-BASE;
			if (ddram_fwd.DDRAM_ADDR==(BASE+VIDEO)/8) competing++;
			else begin
				assert(ddram_fwd.DDRAM_ADDR<(BASE+'h80000)/8);
				reads++;
			end
			latency<=stress ? 16 : 0;
			pending<=16;
		end else if (latency) latency<=latency-1;
		else if (ddram_rev.DDRAM_DOUT_READY) begin
			pending<=pending-1;
			addr<=addr+8;
		end
		if (startup_fwd.initialized && ddram_fwd.DDRAM_WE) check_write();
		if (cache_fwd.invalidate) invalidations++;
	end

	task automatic put(input int data);
		issue_fwd={1'b1,2'd3,10'd0,data};
		do @(posedge clk); while (!copy_fwd.ready);
		@(negedge clk);
		issue_fwd='0;
	endtask
	task automatic run(input int x, input bit load_bus);
		int start;
		origin=2*x;
		stress=load_bus;
		writes=0;
		reads=0;
		invalidations=0;
		start=cycles;
		put(3);
		put(origin);
		put(TARGET);
		put(960);
		put(640);
		put(639|(383<<12));
		wait(copy_fwd.done);
		@(negedge clk);
		assert(!copy_fwd.fault && writes==30720 && reads==2304 && invalidations==writes);
		if (stress) begin assert(competing>0); end
		else begin assert(cycles-start==(x==80 ? 170119 : 170887)); end
		$display("PASS DDR copy x=%d clocks=%d competing sectors=%d",x,cycles-start,competing);
		repeat(3) @(negedge clk);
	endtask
	task automatic restart;
		// Cancel a drain offer after arbitration, before the bridge registers it.
		draining_fwd.valid=1;
		#1;
		assert(draining_rev_take && backend_fwd.send && !ddram_fwd.DDRAM_WE);
		reset=1;
		#1;
		assert(!draining_rev_take && !backend_fwd.send && !startup_fwd.initialized);
		assert(!ddram_fwd.DDRAM_RD && !ddram_fwd.DDRAM_WE);
		@(negedge clk);
		draining_fwd='0;
		reset=0;
		#1;
		assert(!ddram_fwd.DDRAM_WE);
		// The first clear word reaches the pins one clock after it is registered.
		@(negedge clk);
		assert(!startup_fwd.initialized && !ddram_fwd.DDRAM_WE);
		for (int k=0;k<4;k++) begin
			@(negedge clk);
			assert(!startup_fwd.initialized && ddram_fwd.DDRAM_WE);
			assert(ddram_fwd.DDRAM_ADDR==BASE/8+k && ddram_fwd.DDRAM_DIN==0);
		end
		@(negedge clk);
		assert(startup_fwd.initialized && !ddram_fwd.DDRAM_WE && !draining_rev_visible);
		$display("PASS DDR reset cancels drain offer and restarts clear at word zero");
	endtask
	initial begin
		draining_fwd='0;
		issue_fwd='0;
		repeat(3) @(negedge clk);
		reset=0;
		wait(startup_fwd.initialized);
		@(negedge clk);
		restart();
		run(80,0);
		run(81,0);
		run(83,1);
		$finish;
	end
	initial #30000000 $fatal(1,"timeout");
endmodule
