// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Replays the C model's adapter trace (adapter_trace.c) against the disk page behind the system
// I/O decoder: every access and refusal on its own edge, as in the model, and each host transfer
// and returned data by polling, since their latency is the host's.
`timescale 1ns/1ps
module adapter_test;
	bit clk, reset=1, advance=1, push, readonly_image, buffer_wr, irq_seen;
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
	int fd, lines, transfers;
	cons32_system_io dev (.*, .list_owner(1'b0), .disk_target(32'd0), .console_target(32'd0),
		.start_disk(1'b0), .disk_locked(1'b0), .console_locked(1'b0), .disk_idle(), .disk_done(), .disk_failed());
	always @(posedge clk) if (irq_events[3]) irq_seen = 1;
	task automatic fail(input string what);
		$fatal(1, "adapter trace line %0d: %s", lines, what);
	endtask
	task automatic transact(input int op, input bit [31:0] addr, value, input int mask,
		input bit [31:0] expected, input int reason);
		cmd=op;
		address=addr;
		data=value;
		lanes=mask;
		#2;
		if (reason == 7 ? !error : error || !selected || refusal != reason ||
		    (op == 1 && reason == 0 && readback !== expected))
			fail($sformatf("cmd=%0d address=%h q=%h/%h refusal=%0d/%0d error=%b", op, addr, readback,
				expected, refusal, reason, error));
		@(negedge clk);
		cmd=0;
	endtask
	task automatic poll(input bit [31:0] addr, expected);
		bit [31:0] value;
		int edges;
		edges=0;
		do begin
			cmd=1;
			address=addr;
			lanes=15;
			#2;
			if (error || refusal != 0) fail("refused poll");
			value=readback;
			@(negedge clk);
			cmd=0;
			if (++edges > 5000) fail("poll timeout");
		end while (value == 1);
		if (value !== expected) fail($sformatf("poll %h read %h, expected %h", addr, value, expected));
	endtask
	// One hps_io block transfer. A failed READ delivers one halfword short.
	task automatic serve(input int target, input bit [31:0] lba, input int command, success,
		input bit [31:0] argument);
		bit [31:0] sum;
		int words, edges;
		sum=0;
		edges=0;
		words = command == 1 && !success ? 255 : 256;
		while (!sd_rd[target] && !sd_wr[target]) begin
			if (++edges > 100) fail("no host request");
			@(negedge clk);
		end
		if ((sd_rd | sd_wr) != 10'd1 << target || sd_lba != lba || sd_wr[target] != (command == 2))
			fail($sformatf("host request rd=%b wr=%b lba=%h", sd_rd, sd_wr, sd_lba));
		repeat (5) @(negedge clk);
		ack[target]=1;
		for (int i=0; i<words; i++) begin
			buffer_addr=8'(i);
			buffer_data=16'(argument+i);
			buffer_wr=command == 1;
			#2;
			sum+=buffer_q*(i+1);
			@(negedge clk);
		end
		ack=0;
		buffer_wr=0;
		if (command == 2 && sum != argument) fail("written block differs from the model's");
		transfers++;
	endtask
	task automatic mount_slot(input int target, input bit [31:0] sectors, input int ro);
		image_bytes={23'd0,sectors,9'd0};
		readonly_image=ro;
		mount[target]=1;
		@(negedge clk);
		mount=0;
	endtask
	task automatic replay(input string kind);
		int op, mask, reason, target, command, success, count;
		bit [31:0] addr, value, expected;
		if (kind == "A") begin
			count=$fscanf(fd, "%d %h %h %h %h %d", op, addr, value, mask, expected, reason);
			transact(op, addr, value, mask, expected, reason);
		end else if (kind == "P") begin
			count=$fscanf(fd, "%h %h", addr, expected);
			poll(addr, expected);
		end else if (kind == "E") begin
			count=$fscanf(fd, "%d", op);
			repeat (op) @(negedge clk);
		end else if (kind == "M") begin
			count=$fscanf(fd, "%d %h %d", target, value, op);
			mount_slot(target, value, op);
		end else if (kind == "H") begin
			count=$fscanf(fd, "%d %h %d %d %h", target, addr, command, success, value);
			serve(target, addr, command, success, value);
		end else if (kind == "Q") begin
			count=$fscanf(fd, "%d", op);
			if (irq_seen != op) fail("IRQ source 3 differs from the model's");
			irq_seen=0;
		end else if (kind == "R") begin
			reset=1;
			repeat (2) @(negedge clk);
			reset=0;
			irq_seen=0;
		end else fail({"unknown line ", kind});
	endtask
	initial begin
		string path, kind;
		if (!$value$plusargs("trace=%s", path)) $fatal(1, "usage: +trace=FILE");
		fd=$fopen(path, "r");
		if (fd == 0) $fatal(1, "cannot open %s", path);
		repeat (2) @(negedge clk);
		reset=0;
		kind="";
		while (kind != "X") begin
			lines++;
			if ($fscanf(fd, " %s", kind) != 1) fail("truncated trace");
			if (kind != "X") replay(kind);
		end
		$display("Adapter: %0d C-model trace lines and %0d host transfers replayed", lines, transfers);
		$finish;
	end
endmodule
