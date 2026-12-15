// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Exercise both scaler buffers with a row palette change, stalls and
// sixteen-beat indexed reads. There is no DDR response to any write.
module display_write_test;
	import v2_review_pkg::*;
	bit clk, reset=1, blank;
	always #5 clk=!clk;
	guest_fwd_t guest_fwd;
	guest_rev_t guest_rev;
	timebase_fwd_t timebase_fwd;
	timebase_rev_t timebase_rev;
	ddram_fwd_t ddram_fwd;
	ddram_rev_t ddram_rev;
	scaler_fwd_t scaler_fwd;
	scaler_rev_t scaler_rev;
	v2_review dut (.*);
	int cycles, lines, words, returning, first, second, frame;
	wire [31:0] expected = words<512*384 ? first : second;
	wire [31:0] target = frame==0 ? 32'h31400000 : 32'h31000000;
	assign timebase_fwd={cycles[1:0]==3,blank};
	assign ddram_rev.DDRAM_BUSY=cycles%11<3;
	assign ddram_rev.DDRAM_DOUT_READY=returning!=0 && cycles%7!=1;
	assign ddram_rev.DDRAM_DOUT=0;

	always @(posedge clk) begin
		// Keep the current DDR busy and ready inputs stable through sampling.
		cycles <= cycles+1;
		assert(!dut.scan_fwd.fault && !(ddram_fwd.DDRAM_WE && ddram_fwd.DDRAM_RD));
		if(ddram_fwd.DDRAM_RD) begin
			assert(!ddram_rev.DDRAM_BUSY && returning==0);
			assert(ddram_fwd.DDRAM_BURSTCNT==16 && ddram_fwd.DDRAM_ADDR=='h6000000+16*lines);
			returning<=16;
			lines++;
		end else if(ddram_rev.DDRAM_DOUT_READY) returning<=returning-1;
		if(timebase_rev.gfx_ready && ddram_fwd.DDRAM_WE) begin
			assert(!ddram_rev.DDRAM_BUSY && ddram_fwd.DDRAM_BE==255);
			assert(ddram_fwd.DDRAM_ADDR==(target>>3)+words);
			assert(ddram_fwd.DDRAM_DIN=={2{expected}});
			assert(scaler_fwd.FB_BASE!=target || !scaler_fwd.FB_EN);
			words++;
		end
	end

	task automatic put(input int address, data);
		guest_fwd={2'd2,address,4'hf,data};
		do @(posedge clk); while(!guest_rev.ready);
		assert(!guest_rev.error);
		@(negedge clk);
		guest_fwd='0;
	endtask

	task automatic show(input int list, colour);
		lines=0;
		words=0;
		first=colour;
		second=colour^'hffffff;
		put(list,'h80040000);
		put(list+4,first);
		put(list+8,'h80040180);
		put(list+12,second);
		put('hf005c09c,1+2*frame);
		blank=1;
		do @(posedge clk); while(!timebase_rev.irq6);
		@(negedge clk);
		blank=0;
		wait(dut.scan_fwd.done);
		repeat(20) @(negedge clk);
		assert(words==393216 && lines==6144 && returning==0);
		assert(!scaler_fwd.FB_EN || scaler_fwd.FB_BASE!=target);
		scaler_rev.FB_VBL=1;
		repeat(6) @(negedge clk);
		assert(scaler_fwd.FB_EN && scaler_fwd.FB_BASE==target);
		assert(scaler_fwd.FB_WIDTH==1024 && scaler_fwd.FB_HEIGHT==768);
		scaler_rev.FB_VBL=0;
		repeat(6) @(negedge clk);
	endtask

	initial begin
		guest_fwd='0;
		scaler_rev='0;
		repeat(3) @(negedge clk);
		reset=0;
		wait(timebase_rev.gfx_ready);
		@(negedge clk);
		put('hf005c010,1);
		show('hf0258000,'h123456);
		frame=1;
		show('hf025a000,'habcdef);
		$display("PASS 2 wide Copper frames, 6144 source lines each, zero framebuffer reads, swaps at blank");
		$finish;
	end
	initial #90000000 $fatal(1,"display write timeout");
endmodule
