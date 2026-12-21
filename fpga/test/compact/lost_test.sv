// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Lose the device twice without a machine reset (ADR 0070): a LOAD past the
// end of map RAM faults the scratch RAM, and a raster near the top of VRAM
// faults scanout. Each time COMMIT is refused until GFX_CONTROL bit 2 is
// written, and the next COMMIT runs and retires.
module lost_test;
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
	int cycles, returning, engine_resets, scan_resets, retirements, alerts;
	assign timebase_fwd={cycles[1:0]==3,blank};
	assign ddram_rev.DDRAM_BUSY=cycles%13<4;
	assign ddram_rev.DDRAM_DOUT_READY=returning!=0 && cycles%7!=1;
	assign ddram_rev.DDRAM_DOUT=64'h0807060504030201;
	// The scaler takes each finished buffer in its own blank.
	assign scaler_rev={cycles[11:8]==0,1'b0};

	always @(posedge clk) begin
		cycles <= cycles+1;
		if(ddram_fwd.DDRAM_RD) begin
			assert(!ddram_rev.DDRAM_BUSY && returning==0);
			returning<=16;
		end else if(ddram_rev.DDRAM_DOUT_READY) returning<=returning-1;
		if(dut.engine_reset) engine_resets++;
		if(dut.scan_reset) scan_resets++;
		if(dut.dispatch_fwd.retire_ready) retirements++;
		if(timebase_rev.irq10 && !dut.u_control.publish) alerts++;
	end

	task automatic access(input int address, data, input bit write=1, input int reason=0);
		guest_fwd={write ? 2'd2 : 2'd1,address,4'hf,write ? data : 0};
		do @(posedge clk); while(!guest_rev.ready);
		assert(guest_rev.error==(reason!=0) && guest_rev.reason==reason)
			else $fatal(1,"%h: reason %0d, expected %0d",address,guest_rev.reason,reason);
		if(!write) assert(guest_rev.rdata==data)
			else $fatal(1,"%h: read %h, expected %h",address,guest_rev.rdata,data);
		@(negedge clk);
		guest_fwd='0;
	endtask

	task automatic get(input int address, output int data);
		guest_fwd={2'd1,address,4'hf,32'd0};
		do @(posedge clk); while(!guest_rev.ready);
		assert(!guest_rev.error);
		data=guest_rev.rdata;
		@(negedge clk);
		guest_fwd='0;
	endtask

	// One blank publishes any saved result. It waits for an idle scanout.
	task automatic publish;
		blank=1;
		do @(posedge clk); while(!dut.u_control.blank);
		@(negedge clk);
		blank=0;
	endtask

	task automatic surface(input int slot, base, size, flags);
		access('hf0260000+64*slot,base);
		access('hf0260004+64*slot,size);
		access('hf0260008+64*slot,size & 'hffff);
		access('hf026000c+64*slot,flags);
	endtask

	// LOAD four bytes from VRAM into map RAM at byte offset map_base.
	task automatic load_map(input int map_base);
		int target=retirements+1;
		surface(1,'h100000,'h10004,'h80000003);
		surface(2,map_base,'h10004,'h80000023);
		access('hf0260800,1);
		access('hf0260804,2);
		access('hf0260818,'h10004);
		access('hf0264000,'h30000020);
		access('hf0264004,0);
		access('hf005c304,2);
		access('hf005c30c,1);
		wait(retirements==target);
		@(negedge clk);
	endtask

	// Run an END list whose frame shows the raster, then blank until shown.
	task automatic present(input int raster);
		int target=retirements+1;
		access('hf0260000,raster);
		access('hf0260004,raster+'hc0000);
		access('hf0260014,1);
		access('hf0264000,0);
		access('hf005c304,2);
		access('hf005c30c,1);
		wait(retirements==target);
		while(dut.u_control.shown_r!=raster[23:0]) publish();
	endtask

	task automatic acknowledge(input int status);
		access('hf005c308,status,0);
		access('hf005c30c,1,1,4);
		access('hf005c348,1);
		access('hf005c34c,'h10,0);
		access('hf005c304,4);
		access('hf005c308,status & ~'h800,0);
	endtask

	task automatic scratch_overrun;
		int verdict;
		load_map(0);
		access('hf005c308,'h402,0);
		load_map('h4000);
		wait(dut.u_control.lost);
		repeat(4) @(negedge clk);
		assert(engine_resets>=1 && scan_resets==0 && alerts==1);
		get('hf005c314,verdict);
		assert(verdict[15:0]==10) else $fatal(1,"verdict %h",verdict);
		acknowledge('he00);
		load_map(0);
		access('hf005c308,'h402,0);
		assert(alerts==1 && !dut.u_control.lost);
		publish();
		$display("PASS map RAM overrun loses the device, refuses COMMIT until acknowledged, then LOAD retires");
	endtask

	// The faulting raster is not shown again: scanout restarts on VRAM 0.
	task automatic scanout_fault;
		int resets=engine_resets;
		present('hffff00);
		wait(dut.u_control.lost);
		repeat(4) @(negedge clk);
		assert(scan_resets==1 && engine_resets==resets+1 && alerts==2);
		assert(dut.u_control.shown_r==0);
		publish();
		wait(dut.scan_fwd.done);
		@(negedge clk);
		assert(dut.u_control.lost && scan_resets==1 && alerts==2);
		acknowledge('hc00);
		present('h200000);
		wait(dut.scan_fwd.done);
		repeat(20) @(negedge clk);
		assert(!dut.u_control.lost && scan_resets==1 && engine_resets==resets+1 && alerts==2);
		$display("PASS scanout fault loses the device, scans VRAM 0 while LOST, then a new raster scans out");
	endtask

	initial begin
		guest_fwd='0;
		repeat(3) @(negedge clk);
		reset=0;
		wait(timebase_rev.gfx_ready);
		@(negedge clk);
		scratch_overrun();
		scanout_fault();
		$finish;
	end
	initial #90000000 $fatal(1,"device lost timeout");
endmodule
