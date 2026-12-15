// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

`timescale 1ns/1fs
module cpu_graphics_test;
	import v2_review_pkg::*;
	bit gfx_clk, test_hold, test_video_reset;
	bit video_clk;
	always #19.53125 video_clk=!video_clk;
	wire hs,vs,de;
	wire [23:0] rgb;
	initial begin
		#3.90625 gfx_clk = 1;
		forever #7.8125 gfx_clk = !gfx_clk;
	end
	ddram_fwd_t ddram_fwd;
	ddram_rev_t ddram_rev;
	scaler_fwd_t scaler_fwd;
	scaler_rev_t scaler_rev;
	bit clk_mem, cold = 1, warm, download, wr;
	always #3.90625 clk_mem = !clk_mem;
	bit cpu_clk;
	initial begin
		#3.90625 cpu_clk = 1;
		forever #31.25 cpu_clk = !cpu_clk;
	end
	logic [26:0] file_address;
	logic [15:0] file_data;
	wire clk, initialized, loaded, cs_n, ras_n, cas_n, we_n;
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
	// Both PLL edges coincide at memory phase zero. Consume the guest
	// request on the first graphics edge following the falling CPU edge.
	always @(posedge cpu_clk) if (!cold) assert(machine.ram.phase == 0);
	always @(negedge cpu_clk) if (!cold) assert(machine.ram.phase == 4);
	always @(posedge gfx_clk) if (!cold && !machine.video.reset)
		assert(machine.video.due == (machine.ram.phase == 6));

	bit saw_both, saw_pcm, saw_synth, saw_stall;
	int moves, done0, done1, cpu_cycles, last_tick;
	always @(posedge cpu_clk) if (machine.reset) begin
		last_tick=0;
	end else begin
		cpu_cycles++;
		if (machine.audio.tick) begin
			if(last_tick != 0 && !(cpu_cycles-last_tick inside {362,363})) $fatal(1,"audio cadence");
			last_tick=cpu_cycles;
		end
		if (machine.soc.port.lists[0].sequencer.busy && machine.soc.port.lists[1].sequencer.busy) saw_both=1;
		if (machine.soc.list_owner && machine.advance && machine.ready) begin
			if (machine.soc.port.owner) done1++; else done0++;
			if (machine.address == 'hf005b11c && machine.command == 2) moves++;
		end
		if (machine.soc.list_owner && machine.sound_sel && !machine.ready) saw_stall=1;
		if (audio_left == 16'sd4064) saw_pcm=1;
		if (audio_right != 0) saw_synth=1;
	end
	// Stall the video controller during an unrelated PCM transaction.
	bit pcm_progress, list_waited;
	int sample_writes, video_writes;
	always @(posedge cpu_clk)
		if (machine.soc.list_owner && machine.video_ack && machine.command==2) video_writes++;
	always @(posedge cpu_clk)
		if (machine.sound_request && machine.ready && machine.command==2 &&
			machine.address=='hf005b004) sample_writes++;
	initial if ($test$plusargs("audio")) begin
		do @(posedge cpu_clk); while (!(machine.audio.samples.engine.ram_access && machine.address=='hf005b004));
		@(negedge cpu_clk);
		test_hold = 1;
		repeat (400) begin
			@(negedge cpu_clk);
			assert(machine.advance && !machine.video_ack);
		end
		assert(sample_writes==4 && last_tick>0);
		assert(machine.soc.cpu.a_regs[2]=='h12342000);
		test_hold = 0;
		pcm_progress=1;
		do @(negedge cpu_clk); while (!(machine.soc.list_owner && machine.gfx_sel));
		test_hold=1;
		repeat (400) begin
			@(negedge cpu_clk);
			assert(machine.soc.list_owner && machine.address=='hf0260000);
			assert(machine.command==2 && machine.wdata=='h12345678);
			assert(!machine.ready && !machine.video_ack && machine.advance);
		end
		test_hold=0;
		list_waited=1;
	end
	task automatic dsp_test;
		repeat (12000) @(negedge cpu_clk);
		assert(architectural_a2 == 'h44531000);
		assert(machine.soc.cpu.a_regs[3] == 'h44535002);
		assert(machine.soc.cpu.a_regs[4] == 1024);
		assert(machine.soc.cpu.a_regs[6] == 'h4000c);
		assert(machine.soc.cpu.a_regs[7] == 'h000c000c);
		assert(machine.soc.cpu.a_regs[8] == 0);
		assert(audio_left == 16320 && audio_right == 16320);
		$display("PASS CPU -> DSP probe, 1024 consecutive IMAGE words, RUN and stereo output");
	endtask
	task automatic audio_test;
		repeat(15000) @(negedge cpu_clk);
		$display("MMIO sample=%h volume=%d states=%h %h first=%h last=%h IRQ=%h",
			machine.soc.cpu.a_regs[2],machine.soc.cpu.a_regs[3],machine.soc.cpu.a_regs[4],
			machine.soc.cpu.a_regs[6],machine.soc.cpu.a_regs[7],machine.soc.cpu.a_regs[8],machine.soc.cpu.a_regs[9]);
		$display("Audio %d %d DMA %d %d moves %d overlap %b stalls %b",audio_left,audio_right,
			done0,done1,moves,saw_both,saw_stall);
		assert(machine.soc.cpu.a_regs[2]=='h12342000 && machine.soc.cpu.a_regs[3]==128);
		assert(machine.soc.cpu.a_regs[4]==9 && machine.soc.cpu.a_regs[6]==9);
		assert(machine.soc.cpu.a_regs[7]=='h12345678 && machine.soc.cpu.a_regs[8]=='hdeadbeef);
		assert((machine.soc.cpu.a_regs[9]&'h120)=='h120 && machine.irq);
		assert(machine.soc.port.lists[0].sequencer.events=='h10002);
		assert(machine.soc.port.lists[1].sequencer.events=='h10008);
		assert(done0==138 && done1==19 && moves==2 && saw_both && saw_stall);
		assert(list_waited && video_writes==1 && machine.soc.cpu.a_regs[10]=='h12345678);
		assert(saw_pcm && saw_synth && last_tick>0 && pcm_progress && sample_writes==4);
		$display("PASS PCM read and four writes during a 400-clock graphics stall");
		$display("PASS DMA held one video write for 400 clocks, single commit and CPU readback");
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
	initial if ($test$plusargs("hole")) begin
		do @(posedge cpu_clk); while (machine.command!=1 || machine.address!='hf005c3fc);
		assert(machine.probe && !machine.ready && !machine.error);
		@(posedge cpu_clk);
		assert(!machine.gfx_sel && machine.ready && machine.error && machine.ram_error);
		assert(architectural_a2==2 && acks==1);
		$display("PASS registered graphics read followed by unmapped F0 fault");
		$finish;
	end

	task automatic isolation_test;
		logic [63:0] previous;
		// Delay video startup without holding the PCM timebase in reset.
		repeat (400) begin
			@(negedge cpu_clk);
			assert(!machine.gfx_up && !machine.reset && !machine.advance);
			assert(!machine.soc.cpu.clocks && !machine.command && !machine.soc.list_owner);
		end
		assert(last_tick > 0);
		test_hold=1;
		test_video_reset=0;
		wait(machine.gfx_up);
		@(posedge cpu_clk);
		@(negedge cpu_clk);
		assert(!machine.guest_started);
		@(negedge cpu_clk);
		assert(machine.guest_started);
		wait(machine.gfx_sel);
		repeat (400) begin
			@(negedge cpu_clk);
			assert(machine.gfx_sel && !machine.ready && !machine.error);
			assert(machine.advance && !machine.reset && !acks);
		end
		test_hold=0;
		wait(acks==9 && starts==1);
		repeat (100) @(negedge cpu_clk);
		// Once polling the IRQ register, reset only the video port.
		test_video_reset=1;
		wait(!machine.gfx_up);
		@(negedge cpu_clk);
		previous=machine.soc.cpu.clocks;
		repeat (400) begin
			@(negedge cpu_clk);
			assert(!machine.reset && machine.guest_started && machine.advance);
			assert(machine.soc.cpu.clocks==previous+1);
			previous=machine.soc.cpu.clocks;
		end
		assert(cpu_cycles-last_tick < 364 && architectural_a2==2);
		warm=1;
		repeat (2) @(negedge cpu_clk);
		assert(machine.reset && !machine.guest_started && !machine.soc.cpu.clocks);
		assert(!machine.audio.samples.engine.phase);
		warm=0;
		repeat (4) @(negedge cpu_clk);
		assert(!machine.reset && !machine.advance && !machine.soc.cpu.clocks);
		test_video_reset=0;
		wait(machine.soc.cpu.clocks==10);
		assert(machine.gfx_up && machine.guest_started);
		$display("PASS delayed graphics startup, isolated video reset, continuous PCM and warm restart");
	endtask

	initial begin
		int fd;
		test_video_reset=$test$plusargs("isolation");
		scaler_rev='0;
		if ($test$plusargs("audio")) fd=$fopen("audio.uco","rb");
		else if ($test$plusargs("dsp")) fd=$fopen("dsp.uco","rb");
		else if ($test$plusargs("alias")) fd=$fopen("alias.uco","rb");
		else if ($test$plusargs("hole")) fd=$fopen("hole.uco","rb");
		else fd=$fopen("single.uco","rb");
		if(fd==0 || $fread(bytes,fd)!=34824) $fatal(1,"bad image");
		$fclose(fd);
		repeat(3) @(posedge cpu_clk);
		@(negedge clk_mem);
		cold=0;
		wait(initialized);
		@(negedge cpu_clk);
		upload(34824);
		assert(loaded);
		if ($test$plusargs("isolation")) begin
			isolation_test();
			$finish;
		end
		wait(machine.gfx_up);
		if ($test$plusargs("audio")) begin
			audio_test();
			$finish;
		end
		if ($test$plusargs("dsp")) begin
			dsp_test();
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
