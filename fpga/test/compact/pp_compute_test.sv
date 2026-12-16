// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Exercise the complete walker, scratch, cache and DDR bridge under stalls.
module pp_compute_test;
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
	localparam int BASE='h800004;
	int STRIDE, WIDTH, HEIGHT, scan_words, scan_reads;
	int cycles, bytes, elements, length, returning, beat;
	logic [63:0] ram [0:4095];
	bit job, lookup, blank, hold_reply, rejecting;
	bit seen [0:20479];
	bit bulk, scan, raster_read, scan_complete, short_program, jitter;
	int issued, active_clocks, output_wait, beats, read_wait;
	logic [31:0] random_state = 32'h30250103;
	always @(posedge clk) begin
		random_state <= {random_state[30:0], ^(random_state & 32'h80200003)};
		if (dut.u_pp.engine.texture_mode) active_clocks <= active_clocks+1;
		if (dut.u_pp.engine.w_valid) issued <= issued+1;
		if (dut.u_pp.engine.out_valid) begin
			if (dut.u_pp.engine.out_ready) beats <= beats+1;
			else output_wait <= output_wait+1;
		end
		if (dut.download_fwd.valid && !dut.download_rev.ready) read_wait <= read_wait+1;
	end
	assign timebase_fwd={cycles[1:0]==3,blank};
	assign ddram_rev.DDRAM_BUSY=jitter ? random_state[0] : cycles%13<4;
	assign ddram_rev.DDRAM_DOUT_READY=!hold_reply && returning!=0 && (jitter ? random_state[3] : cycles%7!=1);
	assign ddram_rev.DDRAM_DOUT=lookup ? 64'hff123456ff654321 : raster_read ? 0 : ram[beat];

	task automatic check_byte(input int address, input logic [7:0] data);
		int pos, x, y, expected, shift;
		pos=address-BASE;
		x=pos%STRIDE;
		y=pos/STRIDE;
		assert(pos>=0 && x<WIDTH*bytes && y<HEIGHT && !seen[pos]);
		shift=8*(x%bytes);
		expected=((256+x/bytes) >> shift) & 255;
		assert(data==expected) else $fatal(1,"(%d,%d) expected %d got %d",x,y,expected,data);
		seen[pos]=1;
		elements++;
	endtask

	always @(posedge clk) begin
		cycles <= cycles+1;
		if(ddram_fwd.DDRAM_RD) begin
			assert((job || lookup) && !returning && !ddram_rev.DDRAM_BUSY);
			returning<=16;
			beat<=ddram_fwd.DDRAM_ADDR[11:0];
			raster_read<=ddram_fwd.DDRAM_ADDR<'h6100000;
			if(ddram_fwd.DDRAM_ADDR<'h6100000) scan_reads++;
		end else if(ddram_rev.DDRAM_DOUT_READY) begin
			returning<=returning-1;
			beat<=beat+1;
		end
		if(job) assert(!timebase_rev.irq9 && !timebase_rev.irq10);
		if(dut.scan_fwd.done) scan_complete<=1;
		if(timebase_rev.gfx_ready && ddram_fwd.DDRAM_WE && ddram_fwd.DDRAM_ADDR>='h6200000) begin
			assert(scan && !ddram_rev.DDRAM_BUSY && ddram_fwd.DDRAM_BE==255 && !ddram_fwd.DDRAM_DIN);
			scan_words++;
		end else if(timebase_rev.gfx_ready && ddram_fwd.DDRAM_WE) begin
			assert(!ddram_rev.DDRAM_BUSY);
			for(int i=0;i<8;i++)
				if(ddram_fwd.DDRAM_BE[i]) begin
					ram[ddram_fwd.DDRAM_ADDR[11:0]][i*8+:8]<=ddram_fwd.DDRAM_DIN[i*8+:8];
					check_byte((ddram_fwd.DDRAM_ADDR-'h6000000)*8+i,ddram_fwd.DDRAM_DIN[i*8+:8]);
				end
		end
		if(dut.dispatch_rev.complete && !rejecting) begin
			assert(!dut.validation_fwd.data[31]) else $fatal(1,"failed %h",dut.validation_fwd.data);
			assert(elements==WIDTH*HEIGHT*bytes);
		end
	end

	task automatic put(input int address, data);
		guest_fwd={2'd2,address,4'hf,data};
		do @(posedge clk); while(!guest_rev.ready);
		assert(!guest_rev.error);
		@(negedge clk);
		guest_fwd='0;
	endtask


	task automatic get(input int offset, output int data);
		guest_fwd={2'd1,32'hf005c000+offset,4'hf,32'd0};
		do @(posedge clk); while(!guest_rev.ready);
		assert(!guest_rev.error);
		data=guest_rev.rdata;
		@(negedge clk);
		guest_fwd='0;
	endtask

	task automatic refused(input int address, data, reason, input bit wr);
		guest_fwd={wr ? 2'd2 : 2'd1,address,4'hf,data};
		do @(posedge clk); while(!guest_rev.ready);
		assert(guest_rev.error && guest_rev.reason==reason)
			else $fatal(1,"expected %d at %h, got %d",reason,address,guest_rev.reason);
		@(negedge clk);
		guest_fwd='0;
	endtask

	task automatic abort_read(input int token);
		int status;
		hold_reply=1;
		put('hf005c384,token);
		wait(returning!=0);
		@(negedge clk);
		put('hf005c374,0);
		refused('hf005c374,1,4,1);
		hold_reply=0;
		wait(!dut.download_busy);
		get('h388,status);
		assert(!status);
		refused('hf005c38c,0,4,0);
		$display("PASS release during refill, locked reuse and discarded late reply");
	endtask

	task automatic read_job;
		int status, token, word, expected, total, pos, shift, started;
		put('hf0260004,'hc0000);
		put('hf0260014,1);
		started=cycles;
		put('hf005c374,1);
		get('h378,token);
		assert(token==1);
		refused('hf0264000,0,4,1);
		refused('hf005c38c,0,4,0);
		do get('h374,status); while(status==1);
		assert(status==2) else $fatal(1,"job %d, code %h",status,dut.u_control.job_error);
		if (short_program) begin
			assert(issued == WIDTH*HEIGHT*3/4 && beats == WIDTH*HEIGHT*bytes/4);
			$display("output bits=%d job=%d active=%d pairs=%d beats=%d wait=%d",
				8*bytes,cycles-started,active_clocks,issued,beats,output_wait);
		end
		total=WIDTH*HEIGHT*bytes-2;
		put('hf005c37c,1);
		put('hf005c380,total+2);
		refused('hf005c384,token,3,1);
		put('hf005c380,total);
		refused('hf005c384,token+1,3,1);
		if ($test$plusargs("abort")) begin
			abort_read(token);
			return;
		end
		if(scan) begin
			blank=1;
			do @(posedge clk); while(!timebase_rev.irq6);
			@(negedge clk);
			blank=0;
		end
		started=cycles;
		put('hf005c384,token);
		repeat(600) @(negedge clk);
		for(int start=0;start<total;start+=4) begin
			do get('h388,status); while(!status);
			if(bytes==4 && start==0) assert(status==16);
			get('h38c,word);
			expected=0;
			for(int i=0;i<4 && start+i<total;i++) begin
				pos=(1+start+i)%(WIDTH*bytes);
				shift=8*(pos%bytes);
				expected|=(((256+pos/bytes)>>shift)&255)<<(8*i);
			end
			assert(word==expected) else $fatal(1,"at %d expected %h got %h",start,expected,word);
		end
		$display("readback bytes=%0d cycles=%0d scanout=%b wait=%0d",total,cycles-started,scan,read_wait);
		get('h380,status);
		assert(status==0);
		if(scan) begin
			assert(scan_words>0);
			wait(scan_complete);
			assert(scan_reads==2400 && scan_words==153600);
			$display("PASS 640x480 scanout concurrent with readback");
		end
		put('hf005c374,0);
		$display("PASS numerical job, packed subrange and %0d-bit readback",bytes*8);
	endtask

	task automatic pair(input int pc, fetch, alu);
		put('hf0260800+8*pc,fetch);
		put('hf0260804+8*pc,alu);
	endtask

	task automatic bad_program;
		int status;
		put('hf0260004,'hc0000);
		put('hf0260014,1);
		pair(3,0,'h60000001);
		put('hf005c374,1);
		do get('h374,status); while(status==1);
		assert(status==3 && elements==0);
		get('h37c,status);
		assert(status==5) else $fatal(1,"descriptor status %h",status);
		refused('hf005c384,1,4,1);
		put('hf005c374,0);
		$display("PASS third loop refused before first band write");
	endtask

	task automatic check_lookup;
		int before_rgb, after_rgb;
		get(-'hbf80,before_rgb);
		put('hf0260080,'h900000);
		put('hf0260084,'h10100);
		put('hf0260088,256);
		put('hf026008c,'h80000003);
		put('hf0264020,'h16000202);
		put('hf0264024,'h17001202);
		put('hf005c304,2);
		put('hf005c30c,1);
		wait(dut.u_control.saved);
		get(-'hbf80,after_rgb);
		assert(before_rgb==after_rgb && dut.palette_bus_rev.busy);
		assert(dut.u_pp.access[2].remap[128]==32'hff654321);
		assert(dut.u_pp.access[0].remap[191]==32'hff123456);
		blank=1;
		wait(timebase_rev.irq10);
		@(posedge clk);
		@(negedge clk);
		blank=0;
		get(-'hbf80,after_rgb);
		assert(after_rgb=='h654321) else $fatal(1,"palette %h",after_rgb);
		get(-'hbf44,after_rgb);
		assert(after_rgb=='h123456);
		$display("PASS VRAM to all REMAP copies and atomic palette bank at blank");
	endtask

	initial begin
		scan=$test$plusargs("scan");
		bulk=$test$plusargs("bulk");
		short_program=bulk && $test$plusargs("short");
		jitter=$test$plusargs("jitter");
		WIDTH=bulk ? 640 : 5;
		HEIGHT=bulk ? 8 : 5;
		STRIDE=bulk ? 2560 : 24;
		lookup=$test$plusargs("lookup");
		rejecting=$test$plusargs("reject");
		job=$test$plusargs("job");
		bytes=$test$plusargs("word") ? 4 : $test$plusargs("half") ? 2 : 1;
		length=short_program ? 3 : bytes==4 ? 256 : bytes==2 ? 17 : 16;
		guest_fwd='0;
		scaler_rev='0;
		repeat(3) @(negedge clk);
		reset=0;
		wait(timebase_rev.gfx_ready);
		@(negedge clk);
		put('hf0260040,BASE);
		put('hf0260044,(HEIGHT<<16)|(WIDTH*bytes));
		put('hf0260048,STRIDE);
		put('hf026004c,'h80000003);
		pair(0,'h80,'h57800000);  // LDX R15
		if (short_program) pair(1,'hc0,'h07f80100);
		else begin
			pair(1,0,'h6000000f);
			pair(2,0,'h6000000f);
			pair(3,'hc0,'h07f80001);  // ADD R15,R15,1
			pair(4,0,'h64000000);
			pair(5,0,'h64000000);
		end
		pair(length-1,'h40,'h68700000);
		put('hf0264000,'h11000020|((length-1)<<8));
		put('hf0264004,'h22010001|(bytes==4 ? 96 : bytes==2 ? 64 : 32));
		put('hf0264008,bulk ? 8 : 2);
		put('hf026400c,'h20020000);
		put('hf0264014,(HEIGHT<<16)|WIDTH);
		put('hf0264018,'h23000000);
		put('hf026401c,'h40000000);
		if(rejecting) bad_program();
		else if(lookup) check_lookup();
		else if(job) read_job();
		else begin
			put('hf005c304,2);
			put('hf005c30c,1);
			wait(dut.dispatch_fwd.retire_ready);
		end
		@(negedge clk);
		assert(elements==(rejecting ? 0 : WIDTH*HEIGHT*bytes));
		if(!rejecting) $display("PASS %0d pairs, R15 and %0d-bit export",length,bytes*8);
		$finish;
	end
	initial #90000000 $fatal(1,"numerical band timeout");
endmodule
