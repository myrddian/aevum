// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Drive the real copy endpoint, scratch arbitration, fabric and DDR bridge.
// Compare each accepted byte with its source. No simulated memory read is
// available to repair a mask, fetch row padding or verify a write.
module packed_write_test;
	import v2_review_pkg::*;
	bit clk, reset=1;
	always #5 clk=!clk;
	issue_fwd_t issue_fwd;
	copy_fwd_t copy_fwd;
	local_copy_fwd_t local_copy_fwd;
	local_copy_rev_t local_copy_rev;
	local_fwd_t local_fwd;
	local_rev_t local_rev;
	scrub_fwd_t scrub_fwd;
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
	demand_fwd_t demand_fwd;
	demand_rev_t demand_rev;
	assign demand_fwd = '0;
	vr_scratch scratch (.*);
	vr_fabric fabric (.*);
	vr_ddr_bridge #(.CLEAR_LAST(3)) bridge (.*);

	int cycles, writes, reads, invalidations, pending, demand;
	int base, stride, width, height, pitch, row, cursor, bank;
	bit active, logic_fill, unimpeded, contend;
	always @(posedge clk) cycles++;
	assign protection_rev.allow = unimpeded || contend || cycles%11 != 3;
	assign ddram_rev.DDRAM_BUSY = !unimpeded && !contend && cycles%7 < 2;
	assign ddram_rev.DDRAM_DOUT = {8{8'h63}};
	assign ddram_rev.DDRAM_DOUT_READY = pending != 0;
	function automatic logic [7:0] value(input int offset, side);
		return 8'(offset*13 + (offset>>8) + side*41);
	endfunction

	task automatic check_beat;
		int start, x;
		logic [7:0] expected;
		start=base+row*stride;
		assert(active && row<height);
		assert(ddram_fwd.DDRAM_ADDR==('h30000000+cursor)>>3);
		for(int i=0;i<8;i++) begin
			x=cursor+i-start;
			assert(ddram_fwd.DDRAM_BE[i]==(x>=0 && x<width));
			if(x>=0 && x<width) begin
				expected=bank<0 ? (logic_fill ? 8'ha5^8'h63 : 8'ha5) : value(row*pitch+x,bank);
				assert(ddram_fwd.DDRAM_DIN[i*8+:8]==expected)
					else $fatal(1,"bank %d row %d x %d want %x got %x",bank,row,x,expected,ddram_fwd.DDRAM_DIN);
			end
		end
		writes++;
		cursor+=8;
		if(cursor>=start+width) begin
			row++;
			cursor=(start+stride)&~7;
		end
	endtask

	always @(posedge clk) begin
		assert(!(ddram_rev.DDRAM_BUSY && (ddram_fwd.DDRAM_RD || ddram_fwd.DDRAM_WE)));
		if(ddram_fwd.DDRAM_RD) begin
			assert(logic_fill && active && demand==0 && ddram_fwd.DDRAM_BURSTCNT==16);
			assert(ddram_fwd.DDRAM_ADDR==('h30000000+(base&~127))>>3);
			demand++;
			pending<=16;
		end else if(pending!=0) pending<=pending-1;
		if(ddram_fwd.DDRAM_WE && startup_fwd.initialized) check_beat();
		if(local_copy_fwd.valid && local_copy_rev.ready) begin
			assert(active && bank>=0 && local_copy_fwd.be==0);
			assert(local_copy_fwd.space==2+bank && local_copy_fwd.word_index==reads);
			reads++;
		end
		if(cache_fwd.invalidate) invalidations++;
	end

	// Check the integrated scratch and fabric cadence within each aligned
	// 640-pixel row. Row boundaries may drain the FIFO and reset the mask.
	int last_read, last_send, consecutive, pairs, ticks;
	always @(posedge clk) begin
		ticks++;
		if (unimpeded && local_copy_fwd.valid && local_copy_rev.ready) begin
			if (local_copy_fwd.word_index%160) begin
				assert(ticks == last_read + 1);
				consecutive++;
			end
			last_read = ticks;
		end
		if (unimpeded && transfer_fwd.valid && transfer_rev.take) begin
			if (transfer_fwd.beat_index%80) begin
				assert(ticks == last_send + 2);
				pairs++;
			end
			last_send = ticks;
		end
	end

	task automatic preload(input int side);
		for(int i=0;i<8192;i++) begin
			local_fwd={1'b1,2'd3,4'hf,32'd0,18'd0,side[0],i[12:0]};
			for(int j=0;j<4;j++) local_fwd.payload[32+j*8+:8]=value(i*4+j,side);
			do @(posedge clk); while(!local_rev.ready);
			@(negedge clk);
			local_fwd='0;
			do @(posedge clk); while(!local_rev.done);
			assert(!local_rev.fault);
			@(negedge clk);
		end
	endtask

	task automatic issue(input int payload);
		issue_fwd={1'b1,2'd3,10'd0,payload};
		do @(posedge clk); while(!copy_fwd.ready);
		@(negedge clk);
		issue_fwd='0;
	endtask

	task automatic run(input int side, address, w, h, step, input bit xor_mode=0);
		int expected_beats;
		bank=side;
		base=address;
		width=w;
		height=h;
		stride=step;
		pitch=(w+3)&~3;
		row=0;
		reads=0;
		writes=0;
		invalidations=0;
		demand=0;
		cursor=base&~7;
		active=1;
		logic_fill=xor_mode;
		issue(side<0 ? (5 | ('ha5<<11) | (xor_mode<<9)) : (1 | ((side+3)<<3)));
		issue(0);
		issue(base);
		issue(side<0 || h==1 ? 0 : pitch);
		issue(h==1 ? 0 : stride);
		issue(((h-1)<<12) | (w-1));
		while(!copy_fwd.done) @(negedge clk);
		assert(!copy_fwd.fault && row==height && demand==xor_mode);
		expected_beats=0;
		for(int y=0;y<h;y++) expected_beats+=(((base+y*stride)&7)+w+7)/8;
		assert(writes==expected_beats && invalidations==writes);
		assert(reads==(side<0 ? 0 : pitch*h/4));
		active=0;
		@(negedge clk);
	endtask

	// A new PP destination read must get a turn during a long run of
	// copy reads. Sample the opposite bank to distinguish the two replies.
	task automatic competing_reads;
		int waits;
		for (int word=0;word<8;word++) begin
			do @(negedge clk); while (!active || reads<8+word*8);
			waits=0;
			local_fwd={1'b1,2'd3,4'd0,50'd0,1'b1,13'(word)};
			do begin
				@(posedge clk);
				waits++;
				assert(waits<=2);
			end while (!local_rev.ready);
			@(negedge clk);
			local_fwd='0;
			@(posedge clk);
			assert(local_rev.done && !local_rev.fault);
			for (int lane=0;lane<4;lane++)
				assert(local_rev.data[lane*8+:8]==value(word*4+lane,1));
		end
	endtask

	task automatic screen(input bit fast);
		int start, sum_reads, sum_writes;
		unimpeded=fast;
		sum_reads=0;
		sum_writes=0;
		start=cycles;
		for(int i=0;i<10;i++) begin
			run(i%2,i*51*640,640,i==9 ? 21 : 51,640);
			sum_reads+=reads;
			sum_writes+=writes;
		end
		assert(sum_reads==76800 && sum_writes==38400);
		if (unimpeded) begin
			assert(consecutive==159*480 && pairs==79*480);
			$display("PASS ENDB 640x480, one scratch word/clock and one write per two clocks, %d clocks",cycles-start);
		end else
			$display("PASS ENDB 640x480, 76800 scratch reads, 38400 writes, 0 DDR reads in %d stalled clocks",cycles-start);
	endtask

	initial begin
		int start;
		issue_fwd='0;
		local_fwd='0;
		video_fwd='0;
		draining_fwd='0;
		repeat(3) @(negedge clk);
		reset=0;
		wait(scrub_fwd.initialized && startup_fwd.initialized);
		@(negedge clk);
		preload(0);
		preload(1);
		for(int i=0;i<8;i++) begin
			for(int w=1;w<=9;w++) begin
				run(i%2,4096+i,w,3,w+3);
				run(-1,4096+i,w,3,w+3);
			end
			run(i%2,8192+i,639,5,645);
			run(i%2,8192+i,1024,3,1031);
		end
		run(-1,'hfff000,4096,1,4096);
		start=cycles;
		run(-1,0,640,480,640);
		$display("PASS FILL 640x480, %d writes, 0 reads in %d stalled clocks",writes,cycles-start);
		contend=1;
		fork
			begin
				run(0,0,640,1,640);
			end
			begin
				competing_reads();
			end
		join
		contend=0;
		$display("PASS PP destination reads arbitrate during continuous band export");
		screen(0);
		screen(1);
		unimpeded=0;
		run(-1,'h125,1,1,1,1);
		$display("PASS XOR consumed one destination line and wrote one enabled byte");
		$finish;
	end
	initial #15000000 $fatal(1,"packed write timeout");
endmodule
