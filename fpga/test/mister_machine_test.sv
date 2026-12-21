// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns/1fs
module mister_machine_test;
	bit clk_mem, cold = 1, warm, download, wr;
	always #3.90625 clk_mem = !clk_mem;
	logic [26:0] file_address;
	logic [15:0] file_data;
	wire clk, cpu_clk, initialized, loaded, cs_n, ras_n, cas_n, we_n;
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
	wire [31:0] architectural_a2 = machine.one_list.soc.cpu.a_valid[2] ? machine.one_list.soc.cpu.a_regs[2] : 32'd0;
	reg [7:0] bytes [0:34823];
	cons32_machine #(.RAM_BITS(15), .SOUND_BITS(15), .ROM_BITS(8), .WITH_WAIT(1)) machine (
		.*, .SDRAM_CLK(clk), .SDRAM_nCS(cs_n),
		.SDRAM_nRAS(ras_n), .SDRAM_nCAS(cas_n), .SDRAM_nWE(we_n), .SDRAM_A(a), .SDRAM_BA(ba), .SDRAM_DQ(dq));
	sdram_chip #(.CHIP(0), .RAM_BITS(17)) chip0 (.*);
	sdram_chip #(.CHIP(1), .RAM_BITS(17)) chip1 (.*);

	task automatic upload(input int length);
		download = 1;
		for (int i=0; i<length; i+=2) begin
			wr = 1;
			file_address = i;
			file_data = {bytes[i+1],bytes[i]};
			@(negedge cpu_clk);
		end
		wr = 0;
		download = 0;
		@(negedge cpu_clk);
	endtask

	task automatic check_run;
		for (int n=0; n<16 && phase !== 3; n++) @(negedge cpu_clk);
		if (phase !== 3 || machine.one_list.soc.cpu.clocks !== 13 || machine.one_list.soc.cpu.a_regs[2] !== 32'hffff01ff)
			$fatal(1,"memory.uasm phase=%d clocks=%d A2=%h",phase,
			       machine.one_list.soc.cpu.clocks,architectural_a2);
	endtask

	task automatic check_tone(input string filename);
		int fd;
		int changes, trace, fields;
		string path;
		logic [1:0] op;
		logic [2:0] expected_phase;
		logic [3:0] mask;
		logic [33:0] reply;
		logic [31:0] addr, value, a2, stereo;
		logic signed [15:0] last_left, last_right;
		fd = $fopen(filename,"rb");
		if (!fd || $fread(bytes,fd) != 34824) $fatal(1,"invalid tone microcode");
		$fclose(fd);
		@(negedge cpu_clk);
		upload(34824);
		if (!$value$plusargs("trace=%s",path)) $fatal(1,"missing C sound trace");
		trace = $fopen(path,"r");
		if (!trace) $fatal(1,"cannot open C sound trace");
		last_left = 0;
		last_right = 0;
		changes = 0;
		for (int i=0; i<12000; i++) begin
			fields = $fscanf(trace,"%h %h %h %h %h %h %h %h\n",op,addr,value,mask,reply,expected_phase,a2,stereo);
			if (fields != 8) $fatal(1,"incomplete C trace");
			@(posedge cpu_clk);
			if (machine.command !== op || {machine.error,machine.ready,machine.rdata} !== reply ||
			    (op != 0 && (machine.address !== addr || machine.lanes !== mask)) ||
			    (op == 2 && machine.wdata !== value)) $fatal(1,"tone CPU bus edge %0d",i+1);
			@(negedge cpu_clk);
			if (phase !== expected_phase || architectural_a2 !== a2)
				$fatal(1,"tone CPU edge %0d expected phase %d A2 %h got %d %h",
					i+1,expected_phase,a2,phase,architectural_a2);
			if ({audio_right,audio_left} !== stereo)
				$fatal(1,"tone stereo edge %0d expected %h got %h",i+1,stereo,{audio_right,audio_left});
			if (audio_left != last_left && audio_right != last_right) changes++;
			last_left = audio_left;
			last_right = audio_right;
		end
		if (changes < 25 || phase == 3 || phase == 4) $fatal(1,"sound demo failed (%0d changes)",changes);
		$fclose(trace);
		$display("MiSTer sound program: 12000 CPU and stereo edges match C, %0d stereo changes",changes);
	endtask

	int read_refresh, write_refresh;
	always @(posedge clk) if ({ras_n,cas_n,we_n} == 3'b001 && machine.one_list.soc.list_owner) begin
		if (machine.command == 1) read_refresh++;
		if (machine.command == 2) write_refresh++;
	end

	task automatic check_list(input string path, input bit moves);
		int list_pc, events;
		int trace, cmd, addr, payload, mask, age, owner, q, reply, expect_pc, expect_phase, status, copied;
		int edges = 0, local_beats = 0, dma_writes = 0, fields;
		bit local_access;
		trace = $fopen(path,"r");
		if (!trace) $fatal(1,"COPY trace missing");
		while (phase != 3 && phase != 4 && edges < 4096) begin
			fields = $fscanf(trace,"%h %h %h %h %h %h %h %h %h %h %h %h",cmd,addr,payload,mask,age,
			                 owner,q,reply,expect_pc,expect_phase,status,copied);
			if (fields != 12) $fatal(1,"incomplete C trace at edge %0d",edges);
			if (moves && $fscanf(trace,"%h %h",list_pc,events) != 2) $fatal(1,"missing list state");
			@(posedge cpu_clk);
			local_access = owner == 1 && (addr >> 7) == (32'hf005e100 >> 7);
			if (machine.command !== (local_access ? 2'd0 : cmd[1:0]) ||
			    machine.one_list.soc.list_owner !== (owner == 2))
				$fatal(1,"edge %0d C owner %0d cmd %0d addr %h RTL cmd %0d addr %h",edges,owner,cmd,addr,
				       machine.command,machine.address);
			if (local_access) begin
				local_beats++;
				if (machine.one_list.soc.cpu_ready !== reply[0] || machine.one_list.soc.cpu_error !== reply[1] ||
				    (cmd == 1 && machine.one_list.soc.cpu_q !== q))
					$fatal(1,"local MMIO reply at edge %0d",edges);
			end else if (cmd != 0) begin
				if (machine.address !== addr || machine.lanes !== mask[3:0] || machine.bus_waited !== age ||
				    {machine.error,machine.ready} !== reply[1:0] || (cmd == 2 && machine.wdata !== payload) ||
				    (cmd == 1 && reply[0] && machine.rdata !== q))
					$fatal(1,"external transaction at edge %0d addr %h RTL %h",edges,addr,machine.address);
			end
			if (machine.one_list.soc.dma_store !== (owner == 2 && cmd == 2 && reply == 1 && addr[31:15] == 0))
				$fatal(1,"RAM write snoop at edge %0d",edges);
			if (owner == 2 && cmd == 2 && reply == 1) dma_writes++;
			@(negedge cpu_clk);
			if (moves && (machine.one_list.soc.copy_enabled.port.sequencer.events !== events[18:0] ||
			    machine.one_list.soc.copy_enabled.port.sequencer.pc !== list_pc[12:0]))
				$fatal(1,"command PC/events at edge %0d",edges+1);
			if (phase !== expect_phase[2:0] || machine.one_list.soc.cpu.pc !== expect_pc[11:0] ||
			    machine.one_list.soc.copy_enabled.port.sequencer.state !== status[3:0] ||
			    machine.one_list.soc.copy_enabled.port.sequencer.progress !== copied[18:0])
				$fatal(1,"CPU/COPY state at edge %0d",edges);
			edges++;
		end
		if (!moves && !(read_refresh && write_refresh)) $fatal(1,"expected COPY refresh overlaps");
		if (phase !== 3 || $fscanf(trace,"%h",cmd) == 1 || dma_writes != (moves ? 5 : 128) || !local_beats ||
		    machine.one_list.soc.cpu.a_regs[200] !== (moves ? 32'h10008 : 32'ha55a0033))
			$fatal(1,"COPY end edge %0d phase %0d writes %0d MMIO %0d A200 %h",
			       edges,phase,dma_writes,local_beats,machine.one_list.soc.cpu.a_regs[200]);
		$display("MiSTer list matched C through HALT edge %0d: %0d local MMIO beats, %0d writes",
		         edges,local_beats,dma_writes);
		if (!moves) $display("Integrated DMA refresh overlaps: %0d reads, %0d writes",read_refresh,write_refresh);
		$fclose(trace);
	endtask

	initial begin
		string filename;
		int fd;
		if (!$value$plusargs("image=%s",filename)) $fatal(1, "missing memory-demo C32U image");
		fd = $fopen(filename,"rb");
		if (!fd || $fread(bytes,fd) != 34824) $fatal(1, "bad input image");
		$fclose(fd);
		repeat (4) @(negedge clk_mem);
		cold = 0;
		wait (initialized);
		@(negedge cpu_clk);
		upload(16);
		if (loaded !== 0) $fatal(1, "partial microcode ran");
		upload(34824);
		if (!loaded) $fatal(1, "valid C32U rejected");
		if ($value$plusargs("copy_trace=%s",filename)) begin
			check_list(filename,$test$plusargs("moves"));
			$finish;
		end
		check_run();
		warm = 1;
		@(negedge cpu_clk);
		warm = 0;
		check_run();
		$display("MiSTer machine: memory-demo C32U, SDRAM readback FFFF01FF, halt edge 13, warm restart passed");
		if ($value$plusargs("tone=%s",filename)) check_tone(filename);
		$finish;
	end
	initial #7000000 $fatal(1, "machine simulation timed out");
endmodule
