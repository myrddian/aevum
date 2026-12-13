// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns/1fs
module sdram_test #(parameter integer RAM_BITS = 15, CHIP_BITS = RAM_BITS);
	bit clk_mem, power_reset = 1, cpu_reset, host_hold, manual = 1;
	always #3.90625 clk_mem = !clk_mem;
	wire cpu_clk, initialized, ready, error, stopped;
	wire [31:0] rdata;
	wire clk, cs_n, ras_n, cas_n, we_n;
	wire [12:0] a;
	wire [1:0] ba;
	tri [15:0] dq;
	bit [1:0] op;
	bit [3:0] mask;
	bit [31:0] addr, value;
	wire [1:0] cpu_op;
	wire [3:0] cpu_mask;
	tri [31:0] cpu_address, cpu_data;
	bit [2:0] host = 1;
	assign cpu_address = host >= 2 ? addr : 32'bz;
	assign cpu_data = host >= 2 ? value : !manual && cpu_op == 1 ? rdata : 32'bz;

	cons32_processor cpu (.clk(cpu_clk), .reset(cpu_reset || manual), .irq(1'b0), .bus_ready(ready),
		.deny_own(1'b0), .deny_prefetch(1'b0), .bus_reply({error,3'b0}), .host_command(host),
		.address(cpu_address), .data(cpu_data), .bus_command(cpu_op), .bus_lanes(cpu_mask),
		.program_accepted(), .stopped);
	cons32_sdram #(.RAM_BITS(RAM_BITS)) ram (.clk_mem, .external_age(1'b0), .age(2'd0),
		.power_reset, .rom_upload(1'b0), .cpu_reset, .host_hold,
		.command(manual ? op : cpu_op), .address(manual ? addr : cpu_address),
		.wdata(manual ? value : cpu_data), .lanes(manual ? mask : cpu_mask),
		.cpu_clk, .initialized, .ready, .error, .rdata, .SDRAM_CLK(clk),
		.SDRAM_nCS(cs_n), .SDRAM_nRAS(ras_n), .SDRAM_nCAS(cas_n), .SDRAM_nWE(we_n),
		.SDRAM_A(a), .SDRAM_BA(ba), .SDRAM_DQ(dq));
	sdram_chip #(.CHIP(0), .RAM_BITS(CHIP_BITS)) chip0 (.*);
	sdram_chip #(.CHIP(1), .RAM_BITS(CHIP_BITS)) chip1 (.*);
	int read_refresh, write_refresh, cpu_read_refresh, cpu_write_refresh;
	bit checking_vectors;
	realtime previous_edge;
	always @(posedge cpu_clk) begin
		if (previous_edge != 0 && ($realtime-previous_edge < 62.499 || $realtime-previous_edge > 62.501))
			$fatal(1, "guest clock period");
		previous_edge = $realtime;
	end
	always @(posedge clk) begin
		if (initialized && !manual && {ras_n,cas_n,we_n} === 3'b001) begin
			if (cpu_op == 1) cpu_read_refresh++;
			if (cpu_op == 2) cpu_write_refresh++;
		end
		if (checking_vectors && {ras_n,cas_n,we_n} === 3'b001) begin
			if (op == 1) read_refresh++;
			if (op == 2) write_refresh++;
		end
	end

	task automatic check_edge(input logic [33:0] expected);
		#30.25; // sample 1 ns before the rising edge as well as on it
		if ({error,ready,rdata} !== expected) $fatal(1, "late reply at address %h", addr);
		@(posedge cpu_clk);
		if ({error,ready,rdata} !== expected)
			$fatal(1, "op=%d address=%h mask=%h expected=%h got=%h", op, addr, mask, expected, {error,ready,rdata});
		@(negedge cpu_clk);
	endtask

	task automatic compare_vectors;
		string path;
		integer fd, count, fields;
		logic [33:0] expected;
		if (!$value$plusargs("vectors=%s", path)) $fatal(1, "missing vector file");
		fd = $fopen(path,"r");
		if (!fd) $fatal(1, "cannot open %s", path);
		count = 0;
		fields = $fscanf(fd,"%h %h %h %h %h", op, addr, value, mask, expected);
		while (fields == 5) begin
			check_edge(expected);
			count++;
			fields = $fscanf(fd,"%h %h %h %h %h", op, addr, value, mask, expected);
		end
		if (!$feof(fd) || count < 24000) $fatal(1, "incomplete C oracle vectors");
		$fclose(fd);
		$display("SDRAM: %0d guest bus edges match cons32_memory_cycle", count);
	endtask

	task automatic reset_and_hold;
		addr = 0;
		mask = 15;
		op = 2;
		value = 'h12345678;
		check_edge(0);
		check_edge(34'h100000000);
		cpu_reset = 1;
		check_edge(0);
		cpu_reset = 0;
		value = 'hbad0bad0;
		check_edge(0);
		cpu_reset = 1;
		check_edge(0);
		cpu_reset = 0;
		op = 1;
		check_edge(0);
		host_hold = 1;
		repeat (130) check_edge(0);
		host_hold = 0;
		check_edge(34'h112345678);
		op = 0;
	endtask

	task automatic control_word(input int slot, input logic [63:0] code);
		host = 2;
		addr = slot;
		value = code[31:0];
		@(negedge cpu_clk);
		host = 3;
		value = code[63:32];
		@(negedge cpu_clk);
	endtask

	task automatic run_processor(input int refresh_offset);
		string path;
		int fd, edges, fields;
		logic [63:0] code;
		logic [1:0] cmd;
		logic [3:0] lanes;
		logic [31:0] address, data;
		logic [33:0] reply;
		logic [2:0] phase;
		if (!$value$plusargs("trace=%s", path)) $fatal(1, "missing CPU trace");
		fd = $fopen(path,"r");
		for (int slot=0; slot<4; slot++) begin
			if ($fscanf(fd,"%h",code) != 1) $fatal(1, "missing control word");
			control_word(slot, code);
		end
		while (ram.refresh_age != refresh_offset) @(negedge cpu_clk);
		host = 0;
		manual = 0;
		edges = 0;
		phase = 0;
		while (phase != 3 && edges < 32) begin
			fields = $fscanf(fd,"%h %h %h %h %h %h", cmd, address, data, lanes, reply, phase);
			if (fields != 6) $fatal(1, "C trace ended early");
			@(posedge cpu_clk);
			if (cpu_op !== cmd || {error,ready,rdata} !== reply ||
			    (cmd != 0 && (cpu_address !== address || cpu_mask !== lanes)) ||
			    (cmd == 2 && cpu_data !== data)) $fatal(1, "CPU bus mismatch at edge %0d", edges+1);
			edges++;
			@(negedge cpu_clk);
			if (cpu.phase !== phase) $fatal(1, "CPU phase mismatch at edge %0d", edges);
		end
		$fclose(fd);
		if (!stopped || phase != 3) $fatal(1, "CPU did not halt");
		if (refresh_offset == 53)
			$display("SDRAM: processor bus and phase match C through halt on guest edge %0d", edges);
		manual = 1;
		host = 1;
		@(negedge cpu_clk);
	endtask

	initial begin
		repeat (4) @(negedge clk_mem);
		power_reset = 0;
		wait (initialized);
		if (chip0.cold_words != (1 << (RAM_BITS-3)) || chip1.cold_words != (1 << (RAM_BITS-3)))
			$fatal(1, "incomplete cold clear");
		$display("Cold clear complete at %.3f ms", $realtime/1.0e6);
		@(negedge cpu_clk);
		checking_vectors = 1;
		compare_vectors();
		checking_vectors = 0;
		reset_and_hold();
		for (int offset=42; offset<=53; offset++) run_processor(offset);
		if (!cpu_read_refresh || !cpu_write_refresh) $fatal(1, "missing CPU read/write refresh overlap");
		if (!read_refresh || !write_refresh || !chip0.refresh_count || !chip1.refresh_count)
			$fatal(1, "missing refresh/transfer overlap");
		$display("CPU refresh overlaps: reads=%0d writes=%0d", cpu_read_refresh, cpu_write_refresh);
		$display("Refresh with active C bus reads=%0d writes=%0d, max intervals %0d/%0d memory clocks",
			read_refresh, write_refresh, chip0.max_refresh_gap, chip1.max_refresh_gap);
		$finish;
	end
	initial begin
		// A 128 MiB configuration can require over 300 million fast edges to scrub.
		repeat (1 << (RAM_BITS-2)) #100;
		#10000000 $fatal(1, "test timed out");
	end
endmodule
