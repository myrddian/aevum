// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

`timescale 1ns/1fs
module compact_test #(parameter integer RAM_BITS=24);
	import v2_review_pkg::*;
	bit gfx_clk;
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
	reg [7:0] bytes [0:34823];
	cons32_machine #(.RAM_BITS(RAM_BITS), .SOUND_BITS(18), .ROM_BITS(17)) machine (
		.*, .SDRAM_CLK(clk), .SDRAM_nCS(cs_n),
		.SDRAM_nRAS(ras_n), .SDRAM_nCAS(cas_n), .SDRAM_nWE(we_n), .SDRAM_A(a), .SDRAM_BA(ba), .SDRAM_DQ(dq));
	sdram_chip #(.PSX96(1), .CHIP(0), .RAM_BITS(RAM_BITS+1)) chip0 (.*);
	sdram_chip #(.PSX96(1), .CHIP(1), .RAM_BITS(RAM_BITS+1)) chip1 (.*);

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


	// A 16 MiB VRAM window followed by the two output buffers. Only consumers issue line reads.
	logic [63:0] ram[0:4194303];
	logic [21:0] cursor;
	logic [7:0] left;
	int clocks;
	assign ddram_rev.DDRAM_DOUT_READY=left!=0;
	assign ddram_rev.DDRAM_DOUT=ram[cursor];
	assign ddram_rev.DDRAM_BUSY=clocks%17==4;
	always @(posedge gfx_clk) begin
		clocks<=clocks+1;
		if(ddram_fwd.DDRAM_WE) for(int k=0;k<8;k++)
			if(ddram_fwd.DDRAM_BE[k]) ram[ddram_fwd.DDRAM_ADDR[21:0]][k*8+:8]<=ddram_fwd.DDRAM_DIN[k*8+:8];
		if(ddram_fwd.DDRAM_RD) begin
			cursor<=ddram_fwd.DDRAM_ADDR[21:0];
			left<=ddram_fwd.DDRAM_BURSTCNT;
		end else if(left!=0) begin cursor<=cursor+1'b1; left<=left-1'b1; end
	end
`ifdef TEST_COPY
	`include "copy.svh"
`elsif TEST_BANDS
	`include "bands.svh"
`else
	`include "shell.svh"
`endif
`ifdef CONS32_SPLIT_NATIVE
	// A retiring store and its victim use the same physical row even
	// during a dirty replacement. A DMA probe owns the port exclusively.
	`define LOCAL_CACHE machine.soc.cpu.datapath.local_data.cache
	logic [6:0] sampled_row;
	always @(negedge cpu_clk) sampled_row<=`LOCAL_CACHE.lookup_addr[10:4];
	always @(posedge cpu_clk) if (!machine.reset) begin
		if (`LOCAL_CACHE.fill || `LOCAL_CACHE.write_local) begin
			assert(sampled_row==`LOCAL_CACHE.write_addr[10:4]);
			assert(sampled_row==`LOCAL_CACHE.lookup_addr[10:4]);
		end
		if (`LOCAL_CACHE.clean || `LOCAL_CACHE.invalidate)
			assert(sampled_row==`LOCAL_CACHE.lookup_addr[10:4]);
	end
	`undef LOCAL_CACHE
`endif
`ifdef TEST_PROTECTION
	`include "mmu_walks.svh"
	bit observed_user, observed_trap, observed_walk;
	always @(posedge cpu_clk) if (!machine.reset) begin
		if (machine.soc.cpu.user_mode) begin
			observed_user<=1;
			if (machine.soc.cpu.walk_done) observed_walk<=1;
			if (machine.soc.cpu.leave) observed_trap<=1;
			if (machine.cpu_cmd!=0) assert((machine.cpu_addr>>RAM_BITS)==0);
			if (machine.soc.cpu.data_status>1 && machine.soc.cpu.data_access) begin
				assert(!machine.soc.cpu.data_hit && !machine.soc.cpu.store_hit);
				assert(!machine.soc.cpu.start_own && !machine.soc.cpu.retire);
			end
		end
		// Clocks of each privilege change, for the null system call round trip.
		if ($test$plusargs("trace_entry") && machine.soc.cpu.leave)
			$display("LEAVE clock=%0d", machine.soc.cpu.clocks);
		if ($test$plusargs("trace_entry") && machine.soc.cpu.entering)
			$display("ENTER clock=%0d", machine.soc.cpu.clocks);
		if ($test$plusargs("disabled_entry")) begin
			assert(!machine.soc.cpu.user_mode && !machine.soc.cpu.walk_request);
		end else if (phase==3) assert(observed_user && observed_trap && observed_walk && !machine.soc.cpu.user_mode);
	end
`endif
`ifdef CPU_PROFILE
	`include "cpu_profile.svh"
`endif
endmodule
