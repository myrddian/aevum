// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns/1fs
module buffered #(parameter bit CACHE = 1);
	bit clk_mem, power_reset = 1, cpu_reset, host_hold, rom_upload;
	bit external_age = 1;
	bit [1:0] age, command;
	bit [3:0] lanes;
	bit [31:0] address, wdata;
	wire initialized, ready, error;
	wire [31:0] rdata, aux_q;
	bit aux_valid, aux_write;
	bit [15:0] aux_word;
	bit [31:0] aux_data;
	wire aux_accept, aux_reply;
	wire clk, cs_n, ras_n, cas_n, we_n;
	wire [12:0] a;
	wire [1:0] ba;
	tri [15:0] dq;
	always #3.90625 clk_mem = !clk_mem;
	bit cpu_clk;
	initial begin
		#3.90625 cpu_clk = 1;
		forever #15.625 cpu_clk = !cpu_clk;
	end
	cons32_sdram #(.RAM_BITS(15), .SOUND_BITS(18), .ROM_BITS(17), .BUS_AGE(1), .CACHE(CACHE)) ram (
		.*, .SDRAM_CLK(clk), .SDRAM_nCS(cs_n), .SDRAM_nRAS(ras_n), .SDRAM_nCAS(cas_n),
		.SDRAM_nWE(we_n), .SDRAM_A(a), .SDRAM_BA(ba), .SDRAM_DQ(dq));
	sdram_chip #(.HALF_RATE(1), .CHIP(0), .RAM_BITS(19)) chip0 (.*);
	sdram_chip #(.HALF_RATE(1), .CHIP(1), .RAM_BITS(19)) chip1 (.*);

	// Decode the command at launch independently of the precomputed DQM.
	// Check every half-cycle so a one-edge skew or stale mask is visible.
	logic [1:0] expected_high;
	int cold_launches;
	always @(posedge clk_mem) begin
		if (power_reset) begin
			cold_launches <= 0;
			expected_high <= 3;
		end else if (ram.phase[0]) begin
			if (cold_launches < 12800) begin
				cold_launches <= cold_launches + 1;
				expected_high <= 3;
			end else if (ram.step == 1) expected_high <= ram.location[26:25];
			else if (ram.writing && !ram.refreshing && ram.step == 3) expected_high <= ~ram.enables[1:0];
			else if (ram.writing && !ram.refreshing && ram.step == 5) expected_high <= ~ram.enables[3:2];
			else expected_high <= 0;
		end
	end
	always @(negedge clk_mem) assert(a[12:11] === expected_high);

	// Commands and replies change only on odd launch ticks. Sample
	// after each memory edge so a simultaneous CPU capture cannot hide a change.
	logic [38:0] previous_launch;
	always @(negedge clk_mem) begin
		if (!power_reset && ram.phase[0])
			assert({ram.phase[2],ram.step,ram.drive,ram.accepted,ram.reply} === previous_launch);
		previous_launch = {ram.phase[2],ram.step,ram.drive,ram.accepted,ram.reply};
	end
	always @(negedge cpu_clk) if (!power_reset) assert(ram.phase[1:0] == 2);

	int stores, reads, writes, pauses[2][25], refresh_busy;
	bit last_chip;
	realtime previous_pin_edge;
	logic [18:0] launched;
	always @(negedge clk) begin
		#1;
		launched = {cs_n,ras_n,cas_n,we_n,ba,a};
	end
	always @(posedge clk) begin
		if (previous_pin_edge != 0) begin
			assert($realtime - previous_pin_edge == 15.625);
			assert(launched === {cs_n,ras_n,cas_n,we_n,ba,a});
		end
		previous_pin_edge = $realtime;
		if ({ras_n,cas_n,we_n} != 7 && cs_n != last_chip) $fatal(1, "late chip select");
		last_chip = cs_n;
		// Count the high column once per complete write.
		if (initialized && {ras_n,cas_n,we_n} == 3'b100 && a[0]) stores++;
		if (initialized && {ras_n,cas_n,we_n} == 3'b001 && command != 0) refresh_busy++;
	end

	task automatic sample(input logic [33:0] expected);
		@(posedge cpu_clk);
		if ({error,ready,rdata} !== expected)
			$fatal(1, "address=%h op=%d age=%d got %h expected %h", address, command,
			       age, {error,ready,rdata}, expected);
		@(negedge cpu_clk);
		if (expected[32] || command == 0) age = 0;
		else if (age < 3 && !host_hold) age++;
	endtask

	task automatic complete_beat(input logic [33:0] expected);
		int stalls;
		stalls = 0;
		#1;
		while (!ready && stalls < 24) begin
			sample(0);
			stalls++;
			#1;
		end
		sample(expected);
		if (command == 1) begin
			pauses[0][stalls] = pauses[0][stalls] + 1;
			reads++;
		end else begin
			pauses[1][stalls] = pauses[1][stalls] + 1;
			writes++;
		end
	endtask

	// Keep the reference's first wait and compare every completed beat.
	// Extra board cycles must keep READY, ERROR and the data bus clear.
	task automatic compare_vectors;
		int fd, fields;
		string path;
		logic [33:0] expected;
		if (!$value$plusargs("vectors=%s",path)) $fatal(1,"missing vectors");
		fd = $fopen(path,"r");
		if (!fd) $fatal(1,"cannot read vectors");
		while (!$feof(fd)) begin
			fields = $fscanf(fd,"%h %h %h %h %h",command,address,wdata,lanes,expected);
			if (fields == 5) begin
				if (!expected[32]) sample(0);
				else if (expected[33]) sample(expected);
				else begin
					assert(age == 1);
					complete_beat(expected);
				end
			end else if (!$feof(fd)) $fatal(1,"bad vector");
		end
		$fclose(fd);
		assert(reads > 18000 && writes > 4000 && stores == writes && refresh_busy > 0);
		for (int i=0; i<25; i++)
			if (pauses[0][i] || pauses[1][i])
				$display("waits=%d reads=%d writes=%d", i+1, pauses[0][i], pauses[1][i]);
		$display("PASS %d reads %d writes %d refresh overlaps",reads,writes,refresh_busy);
	endtask

	task automatic check_redirect;
		command = 1;
		address = 'h7ffc;
		lanes = 15;
		sample(0);
		address = 4;
		age = 0;
		complete_beat(34'h1ab000002);
		address = 'h7ffc;
		sample(0);
		host_hold = 1;
		repeat (10) sample(0);
		aux_valid = 1;
		aux_word = 'hffff;
		do @(posedge clk_mem); while (!aux_accept);
		@(negedge clk_mem);
		aux_valid = 0;
		wait(aux_reply);
		assert(aux_q == 0);
		repeat (64) sample(0);
		host_hold = 0;
		sample(34'h11234abcd);
		$display("PASS redirect and held response across independent PCM read");
	endtask

	task automatic check_reset;
		int before_writes;
		before_writes = stores;
		command = 2;
		address = 'h800;
		wdata = 'h91ab3456;
		sample(0);
		sample(34'h100000000);
		cpu_reset = 1;
		sample(0);
		cpu_reset = 0;
		wdata = 'hdeadbeef;
		age = 0;
		sample(0);
		cpu_reset = 1;
		sample(0);
		cpu_reset = 0;
		age = 0;
		command = 1;
		complete_beat(34'h191ab3456);
		assert(stores == before_writes + 1);
		$display("PASS committed write survived reset and canceled write did not issue");
	endtask

	// Full stores must be observable immediately. A partial write must
	// discard the old line, and a narrow refill must retain all four bytes.
	task automatic check_cache;
		address = 'h800;
		command = 1;
		sample(0);
		sample(34'h191ab3456);
		command = 2;
		lanes = 4'b0100;
		wdata = 'h00ff0000;
		complete_beat(34'h100000000);
		command = 1;
		complete_beat(34'h100ff0000);
		lanes = 15;
		sample(0);
		sample(34'h191ff3456);
		address = 'h2800;
		command = 2;
		wdata = 'h11223344;
		complete_beat(34'h100000000);
		command = 1;
		sample(0);
		sample(34'h111223344);
		address = 'h800;
		complete_beat(34'h191ff3456);
		$display("PASS one-wait hits, partial store, narrow refill and tag conflict");
	endtask

	initial begin
		repeat(3) @(posedge cpu_clk);
		@(negedge clk_mem);
		power_reset = 0;
		wait(initialized);
		@(negedge cpu_clk);
		compare_vectors();
		check_redirect();
		check_reset();
		if (CACHE) check_cache();
		address = 'hfffe0000;
		command = 2;
		wdata = 'hdeadbeef;
		sample(34'h300000000);
		rom_upload = 1;
		external_age = 0;
		complete_beat(34'h100000000);
		rom_upload = 0;
		external_age = 1;
		command = 1;
		complete_beat(34'h1deadbeef);
		$display("PASS ROM upload, protection and readback");
		$finish;
	end
	initial #30000000 $fatal(1,"timeout");
endmodule
