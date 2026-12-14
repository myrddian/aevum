// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

`timescale 1ns/1fs
module cpu_graphics_test;
	import v2_review_pkg::*;
	bit gfx_clk, test_hold;
	bit video_clk;
	always #19.53125 video_clk=!video_clk;
	wire hs,vs,de;
	wire [23:0] rgb;
	always #7.8125 gfx_clk = !gfx_clk;
	ddram_fwd_t ddram_fwd;
	ddram_rev_t ddram_rev;
	scaler_fwd_t scaler_fwd;
	scaler_rev_t scaler_rev;
	bit clk_mem, cold = 1, warm, download, wr;
	always #3.90625 clk_mem = !clk_mem;
	logic [26:0] file_address;
	logic [15:0] file_data;
	wire clk, cpu_clk, initialized, loaded, cs_n, ras_n, cas_n, we_n;
	bit native_dl, rom_dl;
	wire file_wait;
	bit input_push, mount, readonly_image, ack, buffer_wr;
	bit [31:0] event_word;
	bit [63:0] image_bytes;
	bit [7:0] buffer_addr;
	bit [15:0] buffer_data;
	wire [31:0] sd_lba;
	wire sd_rd, sd_wr;
	wire [15:0] buffer_q;
	wire [2:0] phase;
	wire signed [15:0] audio_left, audio_right;
	wire [12:0] a;
	wire [1:0] ba;
	tri [15:0] dq;
	wire [31:0] architectural_a2 = machine.soc.cpu.a_valid[2] ? machine.soc.cpu.a_regs[2] : 32'd0;
	reg [7:0] bytes [0:34823];
	cons32_machine #(.RAM_BITS(24), .SOUND_BITS(18), .ROM_BITS(17)) machine (
		.*, .SDRAM_CLK(clk), .SDRAM_nCS(cs_n),
		.SDRAM_nRAS(ras_n), .SDRAM_nCAS(cas_n), .SDRAM_nWE(we_n), .SDRAM_A(a), .SDRAM_BA(ba), .SDRAM_DQ(dq));
	sdram_chip #(.HALF_RATE(1), .CHIP(0), .RAM_BITS(25)) chip0 (.*);
	sdram_chip #(.HALF_RATE(1), .CHIP(1), .RAM_BITS(25)) chip1 (.*);

	task automatic upload(input int length);
		download = 1;
		for (int i=0; i<length; i+=2) begin
			wr = 1;
			file_address = i[26:0];
			file_data = {bytes[i+1],bytes[i]};
			@(negedge cpu_clk);
		end
		wr = 0;
		download = 0;
		@(negedge cpu_clk);
	endtask


	// Synthetic ordered reads, with initial VRAM clear reduced in the test build.
	logic [63:0] ram[0:262143];
	logic [17:0] cursor;
	logic [7:0] left;
	int clocks,acks,starts,pubs,frames;
	assign ddram_rev.DDRAM_DOUT_READY=left!=0;
	assign ddram_rev.DDRAM_DOUT=ram[cursor];
	assign ddram_rev.DDRAM_BUSY=clocks%17==4;
	always @(posedge gfx_clk) begin
		clocks<=clocks+1;
		if(ddram_fwd.DDRAM_WE) for(int k=0;k<8;k++)
			if(ddram_fwd.DDRAM_BE[k]) ram[ddram_fwd.DDRAM_ADDR[17:0]][k*8+:8]<=ddram_fwd.DDRAM_DIN[k*8+:8];
		if(ddram_fwd.DDRAM_RD) begin
			cursor<=ddram_fwd.DDRAM_ADDR[17:0];
			left<=ddram_fwd.DDRAM_BURSTCNT;
		end else if(left!=0) begin cursor<=cursor+1'b1; left<=left-1'b1; end
	end
	always @(posedge cpu_clk) if(!machine.reset) begin
		if(phase==4) $fatal(1,"CPU fault pc=%h",machine.soc.cpu.pc);
		if(machine.irq6) frames<=frames+1;
		if(machine.irq9) starts<=starts+1;
		if(machine.irq10) pubs<=pubs+1;
		if(machine.gfx_sel && machine.ready) begin
			acks<=acks+1;
			$display("graphics reply %d %x read %x write %x",
				machine.command,machine.address,machine.rdata,machine.wdata);
			assert(!machine.error && machine.reason==0);
		end
	end
	bit saw_both, saw_pcm, saw_synth, saw_stall;
	int moves, done0, done1, cpu_cycles, last_tick;
	always @(posedge cpu_clk) if (!machine.reset) begin
		cpu_cycles++;
		if (machine.sample_tick) begin
			if(last_tick != 0 && !(cpu_cycles-last_tick inside {362,363})) $fatal(1,"audio cadence");
			last_tick=cpu_cycles;
		end
		if (machine.soc.port.lists[0].sequencer.busy && machine.soc.port.lists[1].sequencer.busy) saw_both=1;
		if (machine.list_owner && machine.advance && machine.ready) begin
			if (machine.soc.port.owner) done1++; else done0++;
			if (machine.address == 'hf005b11c && machine.command == 2) moves++;
		end
		if (machine.list_owner && machine.sound_sel && !machine.ready) saw_stall=1;
		if (audio_left == 16'sd4064) saw_pcm=1;
		if (audio_right != 0) saw_synth=1;
	end
	// Simulate the guest being held after the first sample port request.
	// The SDRAM reply must survive the hold, with the cursor advanced once.
	bit held_reply;
	initial if ($test$plusargs("audio")) begin
		do @(posedge cpu_clk); while (!(machine.audio.samples.engine.ram_access && machine.address=='hf005b004));
		@(negedge cpu_clk);
		$display("HOLD entry state=%d addr=%h cursor=%d",
			machine.audio.samples.engine.state,machine.address,machine.audio.samples.engine.cursor);
		test_hold = 1;
		repeat(400) @(negedge cpu_clk);
		$display("HOLD result advance=%b saved=%b cursor=%d last_tick=%d phase=%d addr=%h",
				  machine.advance,machine.saved,machine.audio.samples.engine.cursor,last_tick,phase,machine.address);
		assert(!machine.advance && machine.saved && machine.audio.samples.engine.cursor==1 && last_tick>0);
		test_hold = 0;
		held_reply=1;
	end
	task automatic audio_test;
		repeat(15000) @(negedge cpu_clk);
		$display("MMIO sample=%h volume=%d states=%h %h first=%h last=%h IRQ=%h",
			machine.soc.cpu.a_regs[2],machine.soc.cpu.a_regs[3],machine.soc.cpu.a_regs[4],
			machine.soc.cpu.a_regs[6],machine.soc.cpu.a_regs[7],machine.soc.cpu.a_regs[8],machine.soc.cpu.a_regs[9]);
		$display("Audio %d %d DMA %d %d moves %d overlap %b stalls %b",audio_left,audio_right,
			done0,done1,moves,saw_both,saw_stall);
		assert(machine.soc.cpu.a_regs[2]=='h20002000 && machine.soc.cpu.a_regs[3]==128);
		assert(machine.soc.cpu.a_regs[4]==9 && machine.soc.cpu.a_regs[6]==9);
		assert(machine.soc.cpu.a_regs[7]=='h12345678 && machine.soc.cpu.a_regs[8]=='hdeadbeef);
		assert((machine.soc.cpu.a_regs[9]&'h120)=='h120 && machine.irq);
		assert(machine.soc.port.lists[0].sequencer.events=='h10002);
		assert(machine.soc.port.lists[1].sequencer.events=='h10008);
		assert(done0==138 && done1==16 && moves==2 && saw_both && saw_stall);
		assert(saw_pcm && saw_synth && last_tick>0 && held_reply);
		$display("PASS 400-clock guest hold, independent audio tick, one sample port commit");
		$display("PASS CPU -> PCM upload/read, synth stereo, 2 lists, 6 opcodes, stalled MOVE, COPY, IRQ5/8");
	endtask
	initial if ($test$plusargs("alias")) begin
		assert($bits(machine.soc.cpu.bus_addr) == 32 && $bits(machine.soc.port.cpu_address) == 32);
		assert($bits(machine.soc.port.address) == 32 && $bits(machine.video.address) == 32);
		do @(posedge cpu_clk); while (machine.reset || machine.command != 2 ||
			machine.address != 32'h0105a004 || !machine.ready);
		assert(machine.error && machine.ram_error && !machine.irq_sel);
		assert(architectural_a2 == 32'h12345678 && machine.soc.cpu.a_regs[3] == 'h120);
		assert(machine.interrupts.enables == 'h120);
		$display("PASS independent RAM and IRQ ENABLE, high address rejected");
		$finish;
	end

	initial begin
		int fd;
		scaler_rev='0;
		if ($test$plusargs("audio")) fd=$fopen("audio.uco","rb");
		else if ($test$plusargs("alias")) fd=$fopen("alias.uco","rb");
		else fd=$fopen("single.uco","rb");
		if(fd==0 || $fread(bytes,fd)!=34824) $fatal(1,"bad image");
		$fclose(fd);
		repeat(4) @(negedge clk_mem);
		cold=0;
		wait(initialized);
		@(negedge cpu_clk);
		upload(34824);
		assert(loaded);
		wait(machine.gfx_up);
		if ($test$plusargs("audio")) begin
			audio_test();
			$finish;
		end
		repeat(5000) @(negedge cpu_clk);
		assert(architectural_a2==2);
		assert(machine.soc.cpu.a_regs[3]=='hffffffff);
		assert(machine.soc.cpu.a_regs[4]==4);
		assert(acks==9 && starts==1 && pubs==0);
		wait(pubs==1);
		repeat(40) @(negedge cpu_clk);
		assert(frames==1 && starts==1);
		assert((machine.soc.cpu.a_regs[6]&'h640)=='h640)
			else $fatal(1,"IRQ pending %x",machine.soc.cpu.a_regs[6]);
		wait(machine.video.graphics.scan_fwd.done);
		scaler_rev.FB_VBL=1;
		repeat(10) @(negedge cpu_clk);
		assert(scaler_fwd.FB_EN && scaler_fwd.FB_WIDTH==640 && scaler_fwd.FB_HEIGHT==480);
		$display("PASS CPU -> one walker, descriptor and list RAM, COMMIT/ONCE, IRQ 6/9/10, frame and scaler enable");
		$finish;
	end
	initial #35000000 $fatal(1,"timeout clk %d phase %d init=%b loaded=%b gfx=%b",
		clocks,phase,initialized,loaded,machine.gfx_up);
endmodule
