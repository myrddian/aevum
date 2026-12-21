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
	bit clk_pin;
	always @(clk_mem) clk_pin<=#1.302 clk_mem;
	// Three memory clocks per CPU cycle, exactly, including fs rounding.
	initial begin
		#3.90625;

		forever begin
			clk_mem=1; #5.208333; clk_mem=0; #5.208334;
			clk_mem=1; #5.208333; clk_mem=0; #5.208333;
			clk_mem=1; #5.208334; clk_mem=0; #5.208333;
		end
	end

	bit cpu_clk;
	initial begin
		#3.90625 cpu_clk = 1;
		forever #15.625 cpu_clk = !cpu_clk;
	end
	logic [26:0] file_address;
	logic [15:0] file_data;
	wire clk, initialized, loaded, cs_n, ras_n, cas_n, we_n;
	bit native_dl, rom_dl;
	wire file_wait;
	bit input_push, readonly_image, buffer_wr;
	bit [9:0] mount, ack;
	bit [31:0] event_word;
	bit [63:0] image_bytes;
	bit [7:0] buffer_addr;
	bit [15:0] buffer_data;
	wire [31:0] sd_lba;
	wire [9:0] sd_rd, sd_wr;
	wire [15:0] buffer_q;
	wire [2:0] phase;
	wire signed [15:0] audio_left, audio_right;
	wire [12:0] a;
	wire [1:0] ba;
	tri [15:0] dq;
	wire [31:0] architectural_a2 = machine.soc.cpu.a_valid[2] ? machine.soc.cpu.a_regs[2] : 32'd0;
	reg [7:0] bytes [0:34823];
	cons32_machine #(.RAM_BITS(24), .ROM_BITS(17)) machine (
		.*, .SDRAM_CLK(clk), .SDRAM_nCS(cs_n),
		.SDRAM_nRAS(ras_n), .SDRAM_nCAS(cas_n), .SDRAM_nWE(we_n), .SDRAM_A(a), .SDRAM_BA(ba), .SDRAM_DQ(dq));
	sdram_chip #(.PSX96(1), .CHIP(0), .RAM_BITS(25)) chip0 (.*);
	sdram_chip #(.PSX96(1), .CHIP(1), .RAM_BITS(25)) chip1 (.*);

	task automatic upload(input int length);
		download = 1;
		do @(negedge cpu_clk); while(file_wait);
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
		if(machine.gfx_aux_irq6) frames<=frames+1;
		if(machine.gfx_aux_irq9) starts<=starts+1;
		if(machine.gfx_aux_irq10) pubs<=pubs+1;
		if(machine.slot0_status!=0) begin
			acks<=acks+1;
			$display("graphics reply %d %x read %x write %x",
				machine.csc.cmd,machine.csc.addr,machine.slot0_rdata,machine.csc.payload);
			assert(machine.slot0_status==1);
		end
	end
	// Exactly three memory periods per CPU edge. Graphics still runs at 2x CPU.
	int memory_ticks, last_memory;
	always @(negedge clk_mem) memory_ticks++;
	always @(posedge cpu_clk) begin
		if (!cold) assert(memory_ticks-last_memory==3);
		last_memory<=memory_ticks;
	end
	always @(posedge gfx_clk) if (!cold && !machine.gfx.video.reset)
		assert(machine.gfx.video.due == cpu_clk);

	bit saw_both, saw_pcm, saw_synth, saw_stall;
	int moves, done0, done1, cpu_cycles, last_tick, line_reads, line_writes;
	always @(posedge cpu_clk) if (machine.reset) begin
		last_tick=0;
	end else begin
		cpu_cycles++;
		if (machine.sound.audio.tick) begin
			if(last_tick != 0 && !(cpu_cycles-last_tick inside {725,726})) $fatal(1,"audio cadence");
			last_tick=cpu_cycles;
		end
		if (machine.csc.lists[0].sequencer.busy && machine.csc.lists[1].sequencer.busy) saw_both=1;
		if (machine.csc.copy_mem && machine.csc.mem_done) begin
			assert(machine.csc.owner==1 && !machine.csc.mem_fault);
			if (machine.csc.mem_write) line_writes++;
			else line_reads++;
		end
		if (machine.csc.from_list && machine.csc.seq_done) begin
			if ((machine.csc.owner==2)) done1++; else done0++;
			assert(!machine.csc.copy_failed);
			if (machine.csc.addr == 'hf005b11c && machine.csc.cmd == 2) moves++;
		end
		if ((machine.csc.from_list && machine.csc.drain) && machine.sound.request && !machine.cpu_done) saw_stall=1;
		if (audio_left == 16'sd4064) saw_pcm=1;
		if (audio_right != 0) saw_synth=1;
	end
	// Stall the video controller during an unrelated PCM transaction.
	bit pcm_progress, list_waited;
	int sample_writes, video_writes;
	always @(posedge cpu_clk)
		if (machine.csc.from_list && machine.slot0_status==1 && machine.csc.cmd==2) video_writes++;
	always @(posedge cpu_clk)
		if (machine.slot1_status==1 && machine.csc.cmd==2 &&
			machine.csc.addr=='hf005b004) sample_writes++;
	initial if ($test$plusargs("audio")) begin
		do @(posedge cpu_clk); while (!(machine.sound.audio.samples.engine.ram_access && machine.csc.addr=='hf005b004));
		@(negedge cpu_clk);
		test_hold = 1;
		repeat (800) begin
			@(negedge cpu_clk);
			assert(machine.sys_aux_advance && !(machine.slot0_status==1));
		end
		assert(sample_writes==4 && last_tick>0);
		assert(machine.pcm_word == 20'hffffc);
		assert(machine.soc.cpu.a_regs[2]=='h12342000);
		test_hold = 0;
		pcm_progress=1;
		do @(negedge cpu_clk); while (!((machine.csc.from_list && machine.csc.drain) && machine.gfx.request));
		test_hold=1;
		repeat (800) begin
			@(negedge cpu_clk);
			assert((machine.csc.from_list && machine.csc.drain) && machine.csc.addr=='hf0260000);
			assert(machine.csc.cmd==2 && machine.csc.payload=='h12345678);
			assert(!machine.cpu_done && !(machine.slot0_status==1) && machine.sys_aux_advance);
		end
		test_hold=0;
		list_waited=1;
	end
	int requests, read_requests, overflows, underflows;
	always @(posedge cpu_clk) if (!machine.reset && ($test$plusargs("stack") || $test$plusargs("indexed"))) begin
		if (machine.cpu_grant && machine.cpu_cmd!=0) begin
			requests++;
			if (machine.cpu_cmd==1) read_requests++;
			if ($test$plusargs("stack")) assert(machine.cpu_addr=='h1000 || machine.cpu_addr=='h1ffc);
		end
		if (machine.soc.cpu.vector_stack) begin
			if (machine.soc.cpu.stack_vector==2) overflows++;
			if (machine.soc.cpu.stack_vector==1) underflows++;
		end
	end
	task automatic stack_test;
		repeat (8000) @(negedge cpu_clk);
		assert(overflows==1 && underflows==1 && machine.soc.cpu.pc==1);
		assert(requests==6 && read_requests==3);
		assert(machine.soc.cpu.live==63 && machine.soc.cpu.tos==4);
		assert(machine.soc.cpu.dsp=='h1000 && machine.soc.cpu.rsp=='h2000);
		assert(architectural_a2==1 && machine.soc.cpu.a_regs[3]==1 && machine.soc.cpu.a_regs[4]==1);
		assert(machine.soc.cpu.a_regs[5]==64 && machine.soc.cpu.a_regs[10]==64);
		assert(machine.soc.cpu.a_regs[6]=='hfffe8000 && machine.soc.cpu.a_regs[7]=='hffffffff);
		assert(machine.soc.cpu.a_regs[8]=='hfffffffe && machine.soc.cpu.a_regs[9]=='h60000);
		assert(!machine.soc.cpu.a_valid[11]);
		$display("PASS private 64 words, precise vectors, CTX count, explicit save/restore and six expected bus transfers");
		$display("PASS signed multiply, Q16 and single-read RPOP multiply");
	endtask
	task automatic dsp_test;
		repeat (30000) @(negedge cpu_clk);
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
		repeat(32000) @(negedge cpu_clk);
		$display("MMIO sample=%h volume=%d states=%h %h first=%h last=%h IRQ=%h",
			machine.soc.cpu.a_regs[2],machine.soc.cpu.a_regs[3],machine.soc.cpu.a_regs[4],
			machine.soc.cpu.a_regs[6],machine.soc.cpu.a_regs[7],machine.soc.cpu.a_regs[8],machine.soc.cpu.a_regs[9]);
		$display("Audio %d %d DMA %d %d moves %d overlap %b stalls %b",audio_left,audio_right,
			done0,done1,moves,saw_both,saw_stall);
		assert(machine.soc.cpu.a_regs[2]=='h12342000 && machine.soc.cpu.a_regs[3]==128);
		assert(machine.soc.cpu.a_regs[4]==9 && machine.soc.cpu.a_regs[6]==9);
		assert(machine.soc.cpu.a_regs[7]=='h12345678 && machine.soc.cpu.a_regs[8]=='hdeadbeef);
		assert((machine.soc.cpu.a_regs[9]&'h120)=='h120 && machine.cpu_irq);
		assert(machine.csc.lists[0].sequencer.events=='h10002);
		assert(machine.csc.lists[1].sequencer.events=='h10008);
		// Three instruction pairs and four descriptor fetches, then 16 line pairs.
		assert(line_reads==16 && line_writes==16);
		assert(machine.csc.lists[0].sequencer.progress==64);
		assert(done0==26 && done1==19 && moves==2 && saw_both && saw_stall);
		assert(list_waited && video_writes==1 && machine.soc.cpu.a_regs[10]=='h12345678);
		assert(saw_pcm && saw_synth && last_tick>0 && pcm_progress && sample_writes==4);
		$display("PASS PCM read and four writes during an 800-clock graphics stall");
		$display("PASS DMA held one video write for 800 clocks, single commit and CPU readback");
		$display("PASS CPU -> PCM upload/read, synth stereo, 2 lists, 6 opcodes, stalled MOVE, COPY, IRQ5/8");
	endtask
	initial if ($test$plusargs("alias")) begin
		assert($bits(machine.soc.cpu.bus_addr) == 32 && $bits(machine.cpu_addr) == 32);
		assert($bits(machine.csc.addr) == 32 && $bits(machine.gfx.video.address) == 32);
		do @(posedge cpu_clk); while (machine.reset || machine.csc.cmd != 2 ||
			machine.csc.addr != 32'h0105a004 || !machine.cpu_done);
		assert(machine.cpu_fault && !machine.slot3_sel);
		assert(architectural_a2 == 32'h12345678 && machine.soc.cpu.a_regs[3] == 'h120);
		assert(machine.devices.interrupts.enables == 'h120);
		$display("PASS independent RAM and IRQ ENABLE, high address rejected");
		$finish;
	end
	initial if ($test$plusargs("hole")) begin
		do @(posedge cpu_clk); while (machine.csc.cmd!=1 || machine.csc.addr!='hf005c3fc);
		do @(posedge cpu_clk); while(!machine.cpu_done);
		assert(!machine.slot0_sel && machine.cpu_fault);
		assert(architectural_a2==2 && acks==3);
		assert(machine.soc.cpu.a_regs[4]==63 && machine.soc.cpu.a_regs[6]==0); // caps bit 5, ADR 0071
		$display("PASS CPU read of graphics version, PP caps and FIFO level before unmapped F0 fault");
		$finish;
	end

	task automatic isolation_test;
		logic [63:0] previous;
		// Delay video startup without holding the PCM timebase in reset.
		repeat (800) begin
			@(negedge cpu_clk);
			assert(!machine.gfx_aux_initialized && !machine.reset && !machine.sys_aux_advance);
			assert(!machine.soc.cpu.clocks && !machine.cpu_cmd && !(machine.csc.from_list && machine.csc.drain));
		end
		assert(last_tick > 0);
		test_hold=1;
		test_video_reset=0;
		wait(machine.sup_start_ready);
		@(negedge cpu_clk);
		assert(machine.parked);
		@(negedge cpu_clk);
		assert((!machine.parked));
		wait(machine.gfx.request);
		repeat (800) begin
			@(negedge cpu_clk);
			assert(machine.gfx.request && !machine.cpu_done && !machine.cpu_fault);
			assert(machine.sys_aux_advance && !machine.reset && !acks);
		end
		test_hold=0;
		wait(acks==9 && starts==1);
		repeat (100) @(negedge cpu_clk);
		// Once polling the IRQ register, reset only the video port.
		test_video_reset=1;
		wait(!machine.gfx_aux_initialized);
		@(negedge cpu_clk);
		previous=machine.soc.cpu.clocks;
		repeat (800) begin
			@(negedge cpu_clk);
			assert(!machine.reset && (!machine.parked) && machine.sys_aux_advance);
			assert(machine.soc.cpu.clocks==previous+1);
			previous=machine.soc.cpu.clocks;
		end
		assert(cpu_cycles-last_tick < 727 && architectural_a2==2);
		warm=1;
		repeat (14) @(negedge cpu_clk);
		assert(machine.reset && !(!machine.parked) && !machine.soc.cpu.clocks);
		assert(!machine.sound.audio.samples.engine.phase);
		warm=0;
		repeat (4) @(negedge cpu_clk);
		assert(!machine.reset && !machine.sys_aux_advance && !machine.soc.cpu.clocks);
		test_video_reset=0;
		wait(machine.soc.cpu.clocks==10);
		assert(machine.gfx_aux_initialized && !machine.parked);
		$display("PASS delayed graphics startup, isolated video reset, continuous PCM and warm restart");
	endtask

	initial begin
		int fd;
		test_video_reset=$test$plusargs("isolation");
		scaler_rev='0;
		if ($test$plusargs("indexed")) fd=$fopen("indexed.uco","rb");
		else if ($test$plusargs("stack")) fd=$fopen("stack.uco","rb");
		else if ($test$plusargs("audio")) fd=$fopen("audio.uco","rb");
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
		wait(machine.gfx_aux_initialized);
		if ($test$plusargs("audio")) begin
			audio_test();
			$finish;
		end
		if ($test$plusargs("indexed")) begin
			repeat (4000) @(negedge cpu_clk);
			assert(machine.soc.cpu.pc==1 && machine.soc.cpu.native_count==5);
			assert(machine.soc.cpu.ir_address==8 && machine.soc.cpu.native_length==6);
			assert(machine.soc.cpu.tos==1 && machine.soc.cpu.nos==4 && machine.soc.cpu.live==64);
			assert(underflows==1 && overflows==1 && requests-read_requests==4);
			$display("PASS native XCH 63, PICK 63 overflow, PUT 63, PICK 62 and full-width invalid index");
			$finish;
		end
		if ($test$plusargs("stack")) begin
			stack_test();
			$finish;
		end
		if ($test$plusargs("dsp")) begin
			dsp_test();
			$finish;
		end
		repeat(9000) @(negedge cpu_clk);
		assert(architectural_a2==2);
		assert(machine.soc.cpu.a_regs[3]=='hffffffff);
		assert(machine.soc.cpu.a_regs[4]==4);
		assert(acks==9 && starts==1 && pubs==0);
		wait(pubs==1);
		repeat(40) @(negedge cpu_clk);
		assert(frames==1 && starts==1);
		assert((machine.soc.cpu.a_regs[6]&'h640)=='h640)
			else $fatal(1,"IRQ pending %x",machine.soc.cpu.a_regs[6]);
		wait(machine.gfx.video.graphics.scan_fwd.done);
		scaler_rev.FB_VBL=1;
		repeat(10) @(negedge cpu_clk);
		assert(scaler_fwd.FB_EN && scaler_fwd.FB_WIDTH==640 && scaler_fwd.FB_HEIGHT==480);
		$display("PASS CPU -> one walker, descriptor and list RAM, COMMIT/ONCE, IRQ 6/9/10, frame and scaler enable");
		$finish;
	end
	initial #35000000 $fatal(1,"timeout clk %d phase %d init=%b loaded=%b gfx=%b",
		clocks,phase,initialized,loaded,machine.gfx_aux_initialized);
endmodule
