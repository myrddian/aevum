// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// ADR 0071. Three true-colour frames draw overlapping, unaligned and clipped
// numerical word DRAWs into the raster back page. Every byte must land once
// in VRAM, the scaler must read the page from VRAM after its blank, a frame
// that starts at publication must not write the page still on screen, and a
// page at the top of VRAM wraps inside VRAM. A commit made while the bank copy
// runs and rewrites only the display pair waits for the copy and draws from the
// inherited list and descriptors. Then the indexed raster returns.
module truecolour_test;
	import v2_review_pkg::*;
	bit clk, reset=1, blank, vbl;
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
	localparam int W=37, H=20, X0=8, Y0=4, PITCH=4096;
	localparam int A='h00112233, B='h00a0b0c0, C='h00ff0102;
	int cycles, returning, page, written, held, fb_writes, raster_reads;
	bit composing;
	bit seen [0:H-1][0:4*W-1];
	assign timebase_fwd={cycles[1:0]==3,blank};
	assign ddram_rev.DDRAM_BUSY=cycles%13<4;
	assign ddram_rev.DDRAM_DOUT_READY=returning!=0 && cycles%7!=1;
	assign ddram_rev.DDRAM_DOUT=0;
	assign scaler_rev={vbl,1'b0};

	function automatic int expected(input int x, y);
		if(y>=15) return C;
		if(x>=3 && x<13 && y>=5 && y<12) return B;
		return A;
	endfunction

	task automatic check_byte(input int vram, input logic [7:0] data);
		int off, x, y, k;
		off=((vram-page)&'hffffff)-(Y0*PITCH+4*X0);
		x=(off%PITCH)/4;
		y=off/PITCH;
		k=off%4;
		assert(off>=0 && x<W && y<H && !seen[y][4*x+k])
			else $fatal(1,"stray byte at VRAM %h, page %h",vram,page);
		assert(data==((expected(x,y)>>(8*k))&255))
			else $fatal(1,"(%0d,%0d) byte %0d: %h",x,y,k,data);
		seen[y][4*x+k]=1;
		written++;
	endtask

	always @(posedge clk) begin
		cycles <= cycles+1;
		assert(!dut.scan_fwd.fault && !dut.u_control.lost);
		// ADR 0038 section 13: a swap never overtakes the copy into the released bank.
		assert(!(dut.u_cp.cp.swap && dut.u_cp.cp.slots.copying));
		if(dut.u_cp.cp.executor.state==dut.u_cp.cp.executor.FINISH && dut.u_cp.cp.executor.reason!=0)
			$display("refuse %0d op=%h imm=%h d0=%h d1=%h d2=%h d3=%h",dut.u_cp.cp.executor.reason,
				dut.u_cp.cp.executor.op,dut.u_cp.cp.executor.imm,dut.u_cp.cp.executor.d0,
				dut.u_cp.cp.executor.d1,dut.u_cp.cp.executor.d2,dut.u_cp.cp.executor.d3);
		if(dut.protection_fwd.check && !dut.protection_rev.allow) held++;
		if(ddram_fwd.DDRAM_RD) begin
			assert(composing && !ddram_rev.DDRAM_BUSY && returning==0);
			returning<=16;
			raster_reads++;
		end else if(ddram_rev.DDRAM_DOUT_READY) returning<=returning-1;
		if(timebase_rev.gfx_ready && ddram_fwd.DDRAM_WE) begin
			assert(!ddram_rev.DDRAM_BUSY);
			if(ddram_fwd.DDRAM_ADDR>='h6200000) begin
				// Only composition writes the scaler windows.
				assert(composing && ddram_fwd.DDRAM_ADDR<'h6300000 && ddram_fwd.DDRAM_BE==255);
				fb_writes++;
			end else begin
				assert(ddram_fwd.DDRAM_ADDR>='h6000000 && !composing);
				for(int i=0;i<8;i++)
					if(ddram_fwd.DDRAM_BE[i])
						check_byte((ddram_fwd.DDRAM_ADDR-'h6000000)*8+i,ddram_fwd.DDRAM_DIN[i*8+:8]);
			end
		end
	end

	task automatic access(input int address, data, input bit write=1, input int reason=0);
		guest_fwd={write ? 2'd2 : 2'd1,address,4'hf,write ? data : 0};
		do @(posedge clk); while(!guest_rev.ready);
		assert(guest_rev.error==(reason!=0) && guest_rev.reason==reason)
			else $fatal(1,"%h: reason %0d, expected %0d",address,guest_rev.reason,reason);
		if(!write && reason==0) assert(guest_rev.rdata==data)
			else $fatal(1,"%h: read %h, expected %h",address,guest_rev.rdata,data);
		@(negedge clk);
		guest_fwd='0;
	endtask

	task automatic pulse_blank;
		blank=1;
		do @(posedge clk); while(!timebase_rev.irq6);
		@(negedge clk);
		blank=0;
	endtask

	task automatic scaler_blank;
		repeat(40) @(negedge clk);
		vbl=1;
		repeat(40) @(negedge clk);
		vbl=0;
		repeat(10) @(negedge clk);
	endtask

	// One fill program: LDU R1,U0 then RESULT R1.
	task automatic build_list;
		access('hf0260800,0);
		access('hf0260804,'h50880000);
		access('hf0260808,0);
		access('hf026080c,'h68100000);
		access('hf0260040,Y0*PITCH+4*X0);
		access('hf0260044,(H<<16)|(4*W));
		access('hf0260048,PITCH);
		access('hf026004c,'h80001003);
		access('hf0264000,'h22010061);
		access('hf0264004,8);
		access('hf0264008,'h11000120);
		access('hf026400c,'h12010000);
		access('hf0264010,A);
		access('hf0264014,'h20020000);
		access('hf0264018,0);
		access('hf026401c,(H<<16)|W);
		access('hf0264020,'h12010000);
		access('hf0264024,B);
		access('hf0264028,'h20020000);
		access('hf026402c,(5<<16)|3);
		access('hf0264030,(7<<16)|10);
		access('hf0264034,'h12010000);
		access('hf0264038,C);
		access('hf026403c,'h20020000);
		access('hf0264040,(15<<16)|16'hfffe);
		access('hf0264044,(9<<16)|50);
		access('hf0264048,'h23000000);
		access('hf026404c,0);
	endtask

	// Only the display pair and the commit: the list and the other descriptors
	// are the words the last commit left (ADR 0038 section 13, item 2).
	task automatic frame_inherited(input int page0, page1, back);
		foreach(seen[y,x]) seen[y][x]=0;
		written=0;
		page=back;
		access('hf0260000,page0);
		access('hf0260004,page1);
		access('hf0260014,'h11);
		access('hf005c304,2);
		access('hf005c30c,1);
	endtask

	task automatic frame(input int page0, page1, back);
		foreach(seen[y,x]) seen[y][x]=0;
		written=0;
		page=back;
		build_list();
		access('hf0260000,page0);
		access('hf0260004,page1);
		access('hf0260014,'h11);
		access('hf005c304,2);
		access('hf005c30c,1);
	endtask

	task automatic finish;
		wait(written==4*W*H);
		repeat(50) @(negedge clk);
		assert(written==4*W*H);
	endtask

	task automatic shown(input int base);
		assert(scaler_fwd.FB_EN && scaler_fwd.FB_BASE==base && scaler_fwd.FB_FORMAT==5'b10110)
			else $fatal(1,"scaler base %h, expected %h",scaler_fwd.FB_BASE,base);
		assert(scaler_fwd.FB_WIDTH==1024 && scaler_fwd.FB_HEIGHT==768 && scaler_fwd.FB_STRIDE==4096);
	endtask

	// A short frame leaves its bank copy running. A commit that rewrites only the
	// display pair is queued behind the copy and draws from the inherited words.
	task automatic inherited_commit;
		assert(dut.u_cp.cp.slots.copying);
		frame_inherited(0,'h300000,0);
		finish();
		pulse_blank();
		scaler_blank();
		shown('h30000000);
		$display("PASS commit queued behind the bank copy drew from the inherited list and descriptors");
	endtask

	// Back to the indexed 640 x 480 raster: composition resumes.
	task automatic indexed_return;
		access('hf005c304,1);
		access('hf005c010,0);
		composing=1;
		pulse_blank();
		wait(dut.scan_fwd.done);
		repeat(20) @(negedge clk);
		assert(fb_writes==153600 && raster_reads==2400);
		scaler_blank();
		assert(scaler_fwd.FB_EN && scaler_fwd.FB_WIDTH==640 && scaler_fwd.FB_STRIDE==2560);
		assert(scaler_fwd.FB_BASE=='h31000000 || scaler_fwd.FB_BASE=='h31400000);
		$display("PASS indexed raster composed again after true colour");
	endtask

	initial begin
		guest_fwd='0;
		repeat(3) @(negedge clk);
		reset=0;
		wait(timebase_rev.gfx_ready);
		@(negedge clk);
		access('hf005c370,63,0);
		access('hf005c010,4,1,3);
		access('hf005c010,3);
		access('hf005c010,3,0);
		frame(0,'h300000,'h300000);
		finish();
		pulse_blank();
		assert(!scaler_fwd.FB_EN);
		scaler_blank();
		shown('h30300000);
		$display("PASS true-colour frame: %0d bytes, three draws, shown from VRAM", written);
		// Frame 2 draws page 0. Frame 3 waits behind its publication and then
		// draws page 1, which the scaler shows until its next blank.
		frame(0,'h300000,0);
		finish();
		frame(0,'h300000,'h300000);
		repeat(6000) @(negedge clk);
		assert(written==0);
		pulse_blank();
		held=0;
		repeat(6000) @(negedge clk);
		assert(written==0 && held>0) else $fatal(1,"wrote %0d during the switch",written);
		scaler_blank();
		shown('h30000000);
		finish();
		pulse_blank();
		scaler_blank();
		shown('h30300000);
		$display("PASS previous page held for %0d grants until the scaler switched", held);
		frame('hfff000,'h300000,'hfff000);
		finish();
		pulse_blank();
		scaler_blank();
		shown('h30fff000);
		$display("PASS page at the top of VRAM wraps inside VRAM");
		frame(0,'h300000,'h300000);
		finish();
		pulse_blank();
		scaler_blank();
		shown('h30300000);
		inherited_commit();
		indexed_return();
		$finish;
	end
	initial begin
		#200000000;
		$display("written=%0d started=%0d published=%0d cs=%0d ctl=%0d saved=%0d run=%0d",
			written,dut.u_control.started,dut.u_control.published,dut.u_control.cs,dut.u_control.ctl,
			dut.u_control.saved,dut.u_control.run);
		$display("front=%0d hold=%0d err=%0d verdict=%h",dut.u_control.front,
			dut.dispatch_fwd.issue_hold,dut.u_control.list_error,dut.u_control.verdict);
		$fatal(1,"true-colour timeout");
	end
endmodule
