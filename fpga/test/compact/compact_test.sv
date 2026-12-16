// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

`timescale 1ns/1fs
module compact_test;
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
	always #3.90625 clk_mem = !clk_mem;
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
	reg [7:0] bytes [0:34823];
	cons32_machine #(.RAM_BITS(24), .SOUND_BITS(18), .ROM_BITS(17)) machine (
		.*, .SDRAM_CLK(clk), .SDRAM_nCS(cs_n),
		.SDRAM_nRAS(ras_n), .SDRAM_nCAS(cas_n), .SDRAM_nWE(we_n), .SDRAM_A(a), .SDRAM_BA(ba), .SDRAM_DQ(dq));
	sdram_chip #(.HALF_RATE(1), .CHIP(0), .RAM_BITS(25)) chip0 (.*);
	sdram_chip #(.HALF_RATE(1), .CHIP(1), .RAM_BITS(25)) chip1 (.*);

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
`ifdef TEST_BANDS
	`include "bands.svh"
`else
	`include "shell.svh"
`endif
endmodule
