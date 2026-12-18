// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// No blank or texture fetch. Any DDR read here is an unwanted turnaround.
module band_output_test;
	import v2_review_pkg::*;
	bit clk, reset=1;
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
	bit stream_mode;
	int BASE, STRIDE, WIDTH, HEIGHT;
	int groups, last_group;
	int cycles, uploaded, pixels, writes, words;
	bit [63:0] seen;
	bit clear_mode;
	int spans, fills, concurrent, hold_until;
	assign timebase_fwd={cycles[1:0]==3,1'b0};
	assign ddram_rev.DDRAM_BUSY=cycles%13<4 || cycles<hold_until;
	assign ddram_rev.DDRAM_DOUT_READY=0;
	assign ddram_rev.DDRAM_DOUT=0;

	task automatic check_pixel(input int address, input logic [7:0] data);
		int pos, x, y, expected;
		pos=address-BASE;
		x=pos%STRIDE;
		y=pos/STRIDE;
		if (stream_mode) begin
			assert(pos==pixels && data==x[7:0]);
			pixels++;
			return;
		end
		assert(pos>=0 && x<WIDTH && y<HEIGHT && !seen[pos]);
		expected=clear_mode ? (x==2 ? 'hfe : x>=1 && x<7 ? 'h57 : 'hab) : x+y;
		assert(data==expected) else $fatal(1,"(%d,%d) expected %d got %d",x,y,expected,data);
		seen[pos]=1;
		pixels++;
	endtask

	always @(posedge clk) begin
		// Keep the current DDR busy and ready inputs stable through sampling.
		cycles <= cycles+1;
		assert(!ddram_fwd.DDRAM_RD);
		// The CP has eight credits including the port. A successful
		// retirement can fund another issue without a ninth credit.
		if (stream_mode && dut.pp_issue.valid && dut.pp_issue.op==1 && dut.pp_shade.ready) begin
			if (groups%7680 != 0) assert(cycles==last_group+1);
			last_group=cycles;
			groups++;
		end
		if(clear_mode && !reset) begin
			assert(!dut.u_pp.engine.launch);
			if(dut.local_fwd.valid && dut.local_rev.ready) begin
				assert(dut.local_fwd.op==3 && dut.local_fwd.mask==0 && dut.local_fwd.payload[14]);
				spans++;
			end
			if(dut.u_scratch.clearing) begin
				fills++;
				if(dut.u_blitter.state!=0 && dut.u_blitter.band) concurrent++;
			end
		end
		if(timebase_rev.gfx_ready && ddram_fwd.DDRAM_WE) begin
			assert(!ddram_rev.DDRAM_BUSY);
			if(uploaded<2) begin
				assert(ddram_fwd.DDRAM_ADDR=='h6000000);
				assert(ddram_fwd.DDRAM_BE==(uploaded ? 8'hf0 : 8'h0f));
				assert(ddram_fwd.DDRAM_DIN[uploaded*32+:32]=='h12345670+uploaded);
				uploaded++;
			end else begin
				writes++;
				for(int i=0;i<8;i++)
					if(ddram_fwd.DDRAM_BE[i])
						check_pixel((ddram_fwd.DDRAM_ADDR-'h6000000)*8+i,ddram_fwd.DDRAM_DIN[i*8+:8]);
			end
		end
		if(dut.local_copy_fwd.valid && dut.local_copy_rev.ready) begin
			if(clear_mode && words==0) hold_until <= cycles+500;
			if (stream_mode) begin
				assert(dut.local_copy_fwd.space==((words/7680)%2 ? 3 : 2));
				assert(dut.local_copy_fwd.word_index==words%7680);
			end else begin
				assert(dut.local_copy_fwd.space==(words>=6 && words<12 ? 3 : 2));
				assert(dut.local_copy_fwd.word_index==words%6);
			end
			words++;
		end
		if(dut.dispatch_rev.complete) begin
			assert(!dut.validation_fwd.data[31]);
			if (stream_mode) begin
				assert(words==76800 && pixels==307200 && writes==38400);
			end else assert(words==15 && pixels==45 && writes==10);
		end
	end

	task automatic put(input int address, data);
		guest_fwd={2'd2,address,4'hf,data};
		do @(posedge clk); while(!guest_rev.ready);
		assert(!guest_rev.error);
		@(negedge clk);
		guest_fwd='0;
	endtask

	task automatic clear_list;
		int base, slot;
		put('hf0264000,'h22010001);
		put('hf0264004,2);
		for(int j=0;j<3;j++) begin
			slot='hf0260800+j*64;
			base='hf0264008+j*16;
			put(slot+4,(19<<26)|(j<<23)|(1<<19)|(j==0 ? 'hab : j==1 ? 'h57 : 'hfe));
			put(slot+12,(23<<26)|(j<<20));
			put(base,'h11000120+j);
			put(base+4,'h20020000);
			// Clip the background at both edges, overlay two words, then just one lane.
			put(base+8,j==0 ? 'hffffffff : j);
			put(base+12,((HEIGHT+2)<<16)|(j==0 ? WIDTH+2 : j==1 ? 6 : 1));
		end
		put('hf0264038,'h23000000);
		put('hf026403c,'h40000000);
	endtask

	task automatic prepare;
		clear_mode=$test$plusargs("clear");
		stream_mode=$test$plusargs("stream");
		BASE=stream_mode ? 'h800000 : 'h800005;
		STRIDE=stream_mode ? 640 : 13;
		WIDTH=stream_mode ? 640 : 9;
		HEIGHT=stream_mode ? 480 : 5;
		guest_fwd='0;
		scaler_rev='0;
		repeat(3) @(negedge clk);
		reset=0;
		wait(timebase_rev.gfx_ready);
		@(negedge clk);
		put('hf005c340,0);
		put('hf005c344,8);
		put('hf005c348,1);
		put('hf0270000,'h12345670);
		put('hf0270004,'h12345671);
		wait(uploaded==2);
		@(negedge clk);
		put('hf0260040,BASE);
		put('hf0260044,(HEIGHT<<16)|WIDTH);
		put('hf0260048,STRIDE);
		put('hf026004c,'h80000003);
	endtask

	task automatic gradient_list;
		put('hf0260804,21<<26);             // LDX R0
		put('hf026080c,stream_mode ? 23<<26 : (22<<26)|(1<<23)); // OUT R0 or LDY R1
		put('hf0260814,(1<<26)|(1<<16));    // ADD R0,R0,R1
		put('hf026081c,23<<26);             // OUT R0
		put('hf0264000,'h06000021);         // SKIPZ over the unavailable STORE
		put('hf0264004,'h31000020);
		put('hf0264008,stream_mode ? 'h11000120 : 'h11000320); // PROG 32, two or four instructions
		put('hf026400c,'h22010001);         // BANDS A/B/A, last band one row
		put('hf0264010,stream_mode ? 48 : 2);
		put('hf0264014,'h20020000);         // DRAW
		put('hf026401c,(HEIGHT<<16)|WIDTH);
		put('hf0264020,'h23000000);         // ENDB
		put('hf0264024,'h40000000);         // FENCE then END
	endtask

	task automatic run_list;
		put('hf005c304,2);
		put('hf005c30c,1);
		wait(dut.dispatch_fwd.retire_ready);
		@(negedge clk);
		assert(!dut.dispatch_fwd.cancel);
		if (stream_mode) begin
			assert(groups==76800 && pixels==307200 && words==76800 && writes==38400);
			$display("PASS CP to PP 640x480, ten bands, one group per clock inside each band, %0d clocks",cycles);
			return;
		end
		assert(pixels==45 && words==15);
		if(clear_mode) begin
			assert(spans==15 && fills==30 && concurrent>0);
			$display("PASS clipped hardware spans, A/B/A overlap, no PP launches or destination reads");
		end else $display("PASS upload, SKIPZ, CP -> PP -> A/B/A -> VRAM and FENCE, zero DDR reads");
	endtask

	initial begin
		prepare();
		if(clear_mode) clear_list();
		else gradient_list();
		run_list();
		$finish;
	end
	initial #40000000 $fatal(1,"band output timeout");
endmodule
