// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns/1ps
module io_test;
	bit clk, reset=1, advance=1, push, readonly_image, buffer_wr;
	bit [9:0] mount, ack;
	always #5 clk=!clk;
	bit clk_mem;
	always #0.625 clk_mem=!clk_mem;
	bit [1:0] cmd;
	bit [31:0] address, data, event_word;
	bit [7:0] buffer_addr;
	bit [15:0] buffer_data;
	bit [63:0] image_bytes;
	bit [3:0] lanes=15;
	wire [3:0] irq_events;
	wire selected, error;
	wire [9:0] sd_rd, sd_wr;
	wire [2:0] refusal;
	wire [31:0] readback, sd_lba;
	wire [15:0] buffer_q;
	cons32_system_io dev (.*,  .list_owner(1'b0), .disk_target(32'd0), .console_target(32'd0),
		.start_disk(1'b0), .disk_locked(1'b0), .console_locked(1'b0), .disk_idle(), .disk_done(), .disk_failed());
	localparam [31:0] DISK=32'hf0054000, INPUT=32'hf0051000, TIMER=32'hf0052000;
	task automatic cycle(input int op, addr, value, mask, expected, reason);
		cmd=op;
		address=addr;
		data=value;
		lanes=mask;
		#2;
		if (!selected || error || refusal !== reason[2:0] || (op==1 && readback !== expected))
			$fatal(1,"cmd=%d addr=%h q=%h/%h reason=%d/%d",op,addr,readback,expected,refusal,reason);
		@(negedge clk);
		cmd=0;
	endtask
	task automatic read_word(input int addr, value);
		cycle(1,addr,0,15,value,0);
	endtask
	task automatic write_word(input int addr, value);
		cycle(2,addr,value,15,0,0);
	endtask
	task automatic transfer(input bit writing, input int seed, input int words);
		wait(sd_wr || sd_rd);
		if (sd_lba != 7 || sd_wr != writing) $fatal(1,"incorrect host request");
		repeat (5) @(negedge clk);
		ack=1;
		for (int i=0;i<words;i++) begin
			buffer_addr=8'(i);
			buffer_data=16'(seed+i);
			buffer_wr=!writing;
			#2;
			if (writing && buffer_q !== 16'(seed+i)) $fatal(1,"host word %d",i);
			@(negedge clk);
		end
		ack=0;
		buffer_wr=0;
		repeat (3) @(negedge clk);
	endtask
	task automatic disk_checks;
		mount=1;
		image_bytes=32*1024*1024;
		@(negedge clk);
		mount=0;
		read_word(DISK+524,65536);
		write_word(DISK+512,7);
		write_word(DISK+520,1);
		read_word(DISK+516,1);
		cycle(1,DISK,0,3,'hffff,4);
		transfer(0,16'h4100,256);
		read_word(DISK+516,2);
		read_word(DISK,32'h41014100);
		read_word(DISK+508,32'h41ff41fe);
		write_word(DISK+520,2);
		transfer(1,16'h4100,256);
		read_word(DISK+516,2);
		write_word(DISK+520,1);
		transfer(0,16'h9900,255);
		read_word(DISK+516,4);
		read_word(DISK,32'h41014100);
		cycle(2,DISK,32'h8899aabb,5,0,0);
		read_word(DISK,32'h419941bb);
		write_word(DISK+512,65536);
		write_word(DISK+520,1);
		read_word(DISK+516,3);
		write_word(DISK+520,0);
		read_word(DISK+516,0);
	endtask
	task automatic mount_disk(input logic [63:0] bytes, input bit ro);
		image_bytes=bytes;
		readonly_image=ro;
		mount=1;
		@(negedge clk);
		mount=0;
	endtask
	task automatic media_checks;
		mount_disk(32*1024*1024,1);
		write_word(DISK+512,7);
		write_word(DISK+520,2);
		repeat(4) @(negedge clk);
		read_word(DISK+516,4);
		mount_disk(512,0);
		write_word(DISK+520,1);
		repeat(4) @(negedge clk);
		read_word(DISK+516,4);
		mount_disk(32*1024*1024,0);
		write_word(DISK+520,1);
		wait(sd_rd);
		@(negedge clk);
		ack=1;
		buffer_addr=0;
		buffer_data=16'hdead;
		buffer_wr=1;
		@(negedge clk);
		reset=1;
		repeat(2) @(negedge clk);
		reset=0;
		buffer_wr=0;
		read_word(DISK+516,0);
		read_word(DISK,0);
		write_word(DISK+512,7);
		write_word(DISK+520,1);
		ack=0;
		transfer(0,16'h7100,256);
		read_word(DISK+516,2);
		read_word(DISK,32'h71017100);
	endtask
	task automatic input_checks;
		for (int i=0;i<33;i++) begin
			push=1;
			event_word=32'h01010004+i;
			@(negedge clk);
		end
		push=0;
		read_word(INPUT,32);
		read_word(INPUT+8,1);
		for (int i=0;i<32;i++) read_word(INPUT+4,32'h01010004+i);
		read_word(INPUT+4,0);
		cycle(1,INPUT,0,3,'hffff,2);
		cycle(2,INPUT,0,15,0,1);
	endtask
	initial begin
		repeat(2) @(negedge clk);
		reset=0;
		read_word(32'hf005d000,1<<24);
		write_word(TIMER,3);
		read_word(TIMER+4,2);
		read_word(TIMER+4,1);
		read_word(TIMER+8,1);
		input_checks();
		disk_checks();
		media_checks();
		$display("System I/O: timers, FIFO, refusals, 512-byte read/write and failed-read rollback passed");
		$finish;
	end
	initial #100000 $fatal(1,"I/O timeout");
endmodule
