// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns/1fs
module io_machine_test;
	bit clk_mem, cold=1, warm, download, native_dl, rom_dl, wr;
	always #3.90625 clk_mem=!clk_mem;
	bit [26:0] file_address;
	bit [15:0] file_data;
	wire file_wait, initialized, loaded, cpu_clk;
	wire [2:0] phase;
	wire signed [15:0] audio_left, audio_right;
	bit input_push, readonly_image, buffer_wr;
	bit [9:0] mount, ack;
	bit [31:0] event_word;
	bit [63:0] image_bytes;
	bit [7:0] buffer_addr;
	bit [15:0] buffer_data;
	wire [31:0] sd_lba;
	wire [9:0] sd_rd, sd_wr;
	wire [15:0] buffer_q;
	wire clk,cs_n,ras_n,cas_n,we_n;
	wire [12:0] a;
	wire [1:0] ba;
	tri [15:0] dq;
	cons32_machine #(.LEGACY_LISTS(1), .RAM_BITS(24), .SOUND_BITS(15), .ROM_BITS(17)) machine (.*, .SDRAM_CLK(clk),
		.SDRAM_nCS(cs_n), .SDRAM_nRAS(ras_n), .SDRAM_nCAS(cas_n), .SDRAM_nWE(we_n),
		.SDRAM_A(a), .SDRAM_BA(ba), .SDRAM_DQ(dq));
	sdram_chip #(.CHIP(0), .RAM_BITS(25)) chip0 (.*);
	sdram_chip #(.CHIP(1), .RAM_BITS(25)) chip1 (.*);
	task automatic send_file(input string path, input int slot);
		int fd, lo, hi;
		fd=$fopen(path,"rb");
		if (!fd) $fatal(1,"missing image %s",path);
		@(negedge cpu_clk);
		{download,native_dl,rom_dl} = 3'b001 << slot;
		file_address=0;
		lo=$fgetc(fd);
		while (lo >= 0) begin
			while (file_wait) @(negedge cpu_clk);
			hi=$fgetc(fd);
			if (hi < 0) $fatal(1,"odd fixture");
			file_data={8'(hi),8'(lo)};
			wr=1;
			@(negedge cpu_clk);
			wr=0;
			file_address+=2;
			lo=$fgetc(fd);
		end
		{download,native_dl,rom_dl}=0;
		$fclose(fd);
		@(negedge cpu_clk);
		wait(!machine.programming);
		$display("Loaded slot %0d (%0d bytes)",slot,file_address);
	endtask
	task automatic serve_sector;
		wait(sd_rd);
		if (sd_lba != 7 || sd_wr) $fatal(1,"unexpected SCSI request");
		while (cycles < 1000) @(negedge cpu_clk);
		ack=1;
		for(int i=0;i<256;i++) begin
			buffer_wr=1;
			buffer_data=16'h4100+16'(i);
			buffer_addr=8'(i);
			@(negedge cpu_clk);
		end
		ack=0;
		buffer_wr=0;
	endtask
	// Bound cold clear, stalled downloads and reset before the first guest instruction.
	initial #(64'd2000000000) $fatal(1,"boot timeout init=%b loaded=%b native=%b rom=%b",
	                               initialized,loaded,machine.native_hold,machine.rom_hold);
	int cycles, last_result, copied, trace;
	int expected_phase, stereo, changed, previous_stereo;
	int ch_status[4], ch_pc[4], events[4];
	for (genvar i=0; i<4; i++) begin : observations
		wire [3:0] state_id = machine.legacy.lists.channels[i].channel.job.state;
		wire [2:0] fault_id = machine.legacy.lists.channels[i].channel.job.error_code;
		always @(negedge cpu_clk) if (cycles>0) begin
			if (ch_status[i] != {21'd0,fault_id,4'd0,state_id} || events[i][23:0] !== machine.legacy.lists.channels[i].events ||
			    ch_pc[i][12:0] !== machine.legacy.lists.channels[i].channel.job.pc)
				$fatal(1,"edge %d channel %d C status %h pc %h events %h, RTL %d pc %d events %h",
				       cycles,i,ch_status[i],ch_pc[i],events[i],state_id,
				       machine.legacy.lists.channels[i].channel.job.pc,machine.legacy.lists.channels[i].events);
		end
	end
	task automatic check_bus;
		int cmd, addr, data, mask, age, source, q, reply, rtl_source;
		rtl_source = machine.list_owner ? 2+int'(machine.legacy.owner) : int'(machine.command!=0);
		if ($fscanf(trace,"%h %h %h %h %h %h %h %h %h %h",cmd,addr,data,mask,age,source,q,reply,expected_phase,stereo)!=10)
			$fatal(1,"missing C trace on edge %d",cycles);
		for (int i=0;i<4;i++)
			if ($fscanf(trace,"%h %h %h",ch_status[i],ch_pc[i],events[i])!=3) $fatal(1,"missing C channel");
		if (cmd!=int'(machine.command) || source!=rtl_source || (cmd!=0 &&
		    (addr!=machine.address || mask!=int'(machine.lanes) || age!=machine.bus_waited ||
		     reply!={29'd0,(machine.reason!=0),machine.error,machine.ready} ||
		     (cmd==2 && data!=machine.wdata) || (cmd==1 && q!=machine.rdata))))
			$fatal(1,"edge %d C %d %h %h age %d reply %h:%h RTL %d %h %h age %d reply %b:%h",
			       cycles,cmd,addr,data,age,reply,q,machine.command,machine.address,machine.wdata,
			       machine.bus_waited,{machine.error,machine.ready},machine.rdata);
	endtask
	always @(negedge cpu_clk) if (cycles>0) begin
		if ({audio_right,audio_left} !== stereo) $fatal(1,"edge %d stereo %h C %h",cycles,{audio_right,audio_left},stereo);
		if (stereo!=previous_stereo) changed++;
		previous_stereo=stereo;
	end
	always @(negedge cpu_clk) if (cycles>0 && phase !== expected_phase[2:0])
		$fatal(1,"phase at edge %d: C %d RTL %d",cycles,expected_phase,phase);
	always @(posedge cpu_clk) if (!machine.reset) begin
		if (phase!=3 && phase!=4) begin
			cycles++;
			check_bus();
		end
		if ($test$plusargs("bus") && machine.ready && (machine.command != 0))
			$display("%d uPC %h npc %h bus %d %h W%h R%h err %b ref %d",
			         cycles,machine.legacy.cpu.pc,machine.legacy.cpu.npc,machine.command,machine.address,
			         machine.wdata,machine.rdata,machine.error,machine.reason);
		if (machine.ready && machine.command==2 && machine.address==32'h6000) last_result=machine.wdata;
		if (machine.legacy.list_complete && machine.command==2 && machine.address>=32'h4000 && machine.address<32'h4200)
			copied++;
		if (phase==4 || (phase==3 && last_result!=32'h600dcafe) || cycles>500000)
			$fatal(1,"phase %d fault %d uPC %h npc %h bus %h result %h cycles %d copied %d",
			       phase,machine.legacy.cpu.fault,machine.legacy.cpu.pc,machine.legacy.cpu.npc,
			       machine.legacy.cpu.bus_addr,last_result,cycles,copied);
		if (phase==3 && last_result==32'h600dcafe) begin
			if (copied!=128 || changed<3) $fatal(1,"copied %d words, %d stereo changes",copied,changed);
			$display("Native I/O and four list channels match C through HALT on edge %0d",cycles);
			$finish;
		end
	end
	initial begin
		string rom, native, ucode, reference;
		if (!$value$plusargs("trace=%s",reference)) $fatal(1,"missing reference");
		trace=$fopen(reference,"r");
		if (!trace) $fatal(1,"cannot open reference");
		if (!$value$plusargs("rom=%s",rom) || !$value$plusargs("native=%s",native) ||
		    !$value$plusargs("ucode=%s",ucode)) $fatal(1,"missing fixture path");
		repeat(4) @(negedge clk_mem);
		cold=0;
		wait(initialized);
		@(negedge cpu_clk);
		image_bytes=32*1024*1024;
		mount=1;
		@(negedge cpu_clk);
		mount=0;
		send_file(rom,0);
		send_file(native,1);
		send_file(ucode,2);
		while(cycles<15) @(negedge cpu_clk);
		event_word=32'h01010004;
		input_push=1;
		@(negedge cpu_clk);
		input_push=0;
		serve_sector();
	end
endmodule
