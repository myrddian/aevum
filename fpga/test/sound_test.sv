// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns/1fs
module sound_test #(parameter integer RAM_BITS = 15, SOUND_BITS = 15, CHIP_BITS = SOUND_BITS + 1);
	bit clk_mem, cold = 1, reset = 1, stopped;
	always #3.90625 clk_mem = !clk_mem;
	wire cpu_clk, initialized, guest_edge, irq, selected, error;
	wire aux_valid, aux_write, aux_urgent, aux_accept, aux_reply, aux_other;
	wire [18:0] aux_word;
	wire [31:0] aux_data, aux_q, rdata;
	wire signed [15:0] left, right;
	wire [31:0] ram_data;
	wire ram_error, ram_ready;
	wire [2:0] reason;
	wire clk, cs_n, ras_n, cas_n, we_n;
	wire [12:0] a;
	wire [1:0] ba;
	tri [15:0] dq;
	bit [1:0] command;
	bit [31:0] address, wdata;
	bit [3:0] lanes;
	cons32_audio_bus audio (.*, .pcm_ingress(32'd0), .device_events(9'd0), .frame(), .sample_phase(),
		.clk(cpu_clk), .advance(!reset && !stopped));
	cons32_sdram #(.RAM_BITS(RAM_BITS), .SOUND_BITS(SOUND_BITS)) ram (.*, .power_reset(cold),
		.external_age(1'b0), .age(2'd0),
		.rom_upload(1'b0), .cpu_reset(reset),
		.host_hold(1'b0), .command(selected ? 2'd0 : command), .error(ram_error), .ready(ram_ready),
		.rdata(ram_data), .SDRAM_CLK(clk),
		.SDRAM_nCS(cs_n), .SDRAM_nRAS(ras_n), .SDRAM_nCAS(cas_n), .SDRAM_nWE(we_n),
		.SDRAM_A(a), .SDRAM_BA(ba), .SDRAM_DQ(dq));
	sdram_chip #(.CHIP(0), .RAM_BITS(CHIP_BITS)) chip0 (.*);
	sdram_chip #(.CHIP(1), .RAM_BITS(CHIP_BITS)) chip1 (.*);
	wire [43:0] result = selected ? {1'b0,reason,5'b0,|reason,error,command != 0,rdata} :
	                     {10'd0,ram_error,ram_ready,ram_data};
	task automatic check_warm_ram;
		@(negedge cpu_clk);
		reset = 1;
		@(posedge cpu_clk);
		#1;
		stopped = 0;
		reset = 0;
		command = 1;
		address = 32'hf005b000;
		lanes = 15;
		@(negedge cpu_clk);
		if (rdata !== 0 || irq || {right,left} !== 0) $fatal(1,"warm reset registers");
		@(posedge cpu_clk);
		#1;
		command = 2;
		wdata = 16;
		@(posedge cpu_clk);
		#1;
		command = 1;
		address = 32'hf005b004;
		@(negedge cpu_clk);
		#30.25;
		if (rdata !== 32'h7004) $fatal(1,"warm reset lost sample RAM");
	endtask

	int count, frames, audible, refreshes, frame_refreshes, last_refreshes;
	always @(posedge clk) if (!reset && {ras_n,cas_n,we_n} == 3'b001) refreshes++;
	initial begin
		string path;
		integer fd, fields;
		logic [43:0] expected;
		logic [31:0] next_addr, next_data;
		logic [3:0] next_lanes;
		logic [1:0] next_command;
		logic expected_irq, frame;
		logic [31:0] pcm, previous = 0, presented = 0;
		if (!$value$plusargs("vectors=%s",path)) $fatal(1,"sound vectors required");
		fd = $fopen(path,"r");
		if (!fd) $fatal(1,"failed to open vectors");
		repeat (4) @(negedge clk_mem);
		cold = 0;
		wait (initialized);
		@(posedge cpu_clk);
		#1;
		reset = 0;
		while (!$feof(fd)) begin
			fields = $fscanf(fd,"%h %h %h %h %h %h %h %h\n",
				next_command,next_addr,next_data,next_lanes,expected,expected_irq,frame,pcm);
			{command,address,wdata,lanes} = {next_command,next_addr,next_data,next_lanes};
			if (fields != 8) $fatal(1,"incomplete sound vector");
			@(negedge cpu_clk);
			#30.25;
			if (result !== expected)
				$fatal(1,"edge %0d cmd %d sel %b addr %h expected %h got %h",count,command,selected,address,expected,result);
			@(posedge cpu_clk);
			if (result !== expected || audio.frame !== frame) $fatal(1,"bus/frame edge %0d",count);
			#1;
			if (irq !== expected_irq) $fatal(1,"IRQ edge %0d",count);
			if (frame) begin
				presented = previous;
				previous = pcm;
				if (pcm != 0) audible++;
				if (refreshes != last_refreshes) frame_refreshes++;
				frames++;
			end
			if ({right,left} !== presented)
				$fatal(1,"stereo edge %0d expected %h got %h",count,presented,{right,left});
			last_refreshes = refreshes;
			count++;
		end
		stopped = 1;
		command = 0;
		if (!frame) $fatal(1,"trace must halt on a sample tick");
		repeat ((count*441 % 160000 >= 358) ? 362 : 363) @(posedge cpu_clk);
		#1;
		if ({right,left} !== previous) $fatal(1,"lost final frame on CPU halt");
		if (audible < 100 || refreshes < 100 || frame_refreshes == 0) $fatal(1,"missing sound or refresh coverage");
		$display("Sound matches C: %0d edges, %0d stereo frames, %0d refreshes",count,frames,refreshes);
		$display("Sample ticks sharing a CPU cycle with SDRAM refresh: %0d",frame_refreshes);
		check_warm_ram();
		$finish;
	end
endmodule
