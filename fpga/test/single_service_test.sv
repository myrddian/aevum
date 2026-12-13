// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns/1ps
module single_service_test;
	bit clk, reset, advance = 1, terminal_edge, cpu_busy_next, ready, bus_fault;
	always #5 clk = !clk;
	bit [1:0] cpu_command, cpu_waited;
	bit [3:0] cpu_lanes = 15;
	bit [31:0] cpu_address, cpu_data, rdata;
	bit [31:0] next_edge;
	wire list_owner, cpu_hold, prefetch_hold, cpu_ready, cpu_error;
	wire [2:0] refusal;
	wire [31:0] cpu_rdata, address, wdata;
	wire [1:0] command, waited;
	wire [3:0] lanes;
	cons32_single_cpu_port dut (.*);

	task automatic replay_bank;
		string path;
		int fd, fields, word_value, rdy, err, why, n;
		if (!$value$plusargs("bank=%s",path)) $fatal(1,"missing C trace");
		fd = $fopen(path,"r");
		if (!fd) $fatal(1,"could not open C trace");
		while (!$feof(fd)) begin
			fields = $fscanf(fd,"%h %h %h %h %h %h %h %h",cpu_command,cpu_address,cpu_data,cpu_lanes,
			                 word_value,rdy,err,why);
			if (fields != 8) begin
				if ($feof(fd)) break;
				$fatal(1,"truncated C trace");
			end
			@(posedge clk);
			if (list_owner || command != 0 || cpu_ready !== rdy[0] || cpu_error !== err[0] ||
			    refusal !== why[2:0] || cpu_rdata !== word_value)
				$fatal(1,"MMIO address %h data %h expected %h, refusal %d/%d",cpu_address,cpu_rdata,word_value,refusal,why);
			@(negedge clk);
			n++;
		end
		$fclose(fd);
		if (!n) $fatal(1,"empty C trace");
		$display("%0d COPY channel MMIO transactions matched C",n);
	endtask

	task automatic reg_access(input bit writing, input int regno, input int word_value);
		cpu_command = writing ? 2 : 1;
		cpu_address = 32'hf005e100 + 4*regno;
		cpu_data = word_value;
		@(posedge clk);
		if (list_owner || command != 0 || !cpu_ready || cpu_error || refusal || (!writing && cpu_rdata !== word_value))
			$fatal(1,"MMIO register %d data %h expected %h",regno,cpu_rdata,word_value);
		@(negedge clk);
	endtask

	// A CPU request on the next edge and a currently presented one each keep the slot.
	// Once granted, this single list beat holds its address and payload until completion.
	task automatic beat(input int cmd, input int addr, input int word_value);
		cpu_busy_next = 1;
		cpu_command = 0;
		@(negedge clk);
		if (list_owner) $fatal(1,"list displaced next CPU request");
		cpu_busy_next = 0;
		cpu_command = 1;
		cpu_address = 'h5e128;
		ready = 1;
		@(posedge clk);
		if (list_owner || command != 1 || address != cpu_address || !cpu_ready)
			$fatal(1,"CPU RAM request displaced or aliased MMIO");
		@(negedge clk);
		cpu_command = 0;
		ready = 0;
		@(negedge clk);
		rdata = word_value;
		for (int delay=0; delay<5; delay++) begin
			ready = delay == 4;
			@(posedge clk);
			if (!list_owner || command != cmd || address !== addr || lanes != 15 || (cmd == 2 && wdata !== word_value) ||
			    cpu_hold != !ready || cpu_ready || waited != (delay < 3 ? delay : 3))
				$fatal(1,"DMA beat %d at %h, expected %d at %h",command,address,cmd,addr);
			@(negedge clk);
		end
		if (list_owner) $fatal(1,"list retained bus after completion");
	endtask

	initial begin
		reset = 1;
		@(negedge clk);
		reset = 0;
		replay_bank();
		reset = 1;
		@(negedge clk);
		reset = 0;
		cpu_lanes = 15;
		reg_access(1,0,'h104);
		reg_access(1,1,2);
		reg_access(1,2,'h204);
		reg_access(1,3,1);
		reg_access(1,9,1);
		beat(1,'h104,'h30000000);
		beat(1,'h108,0);
		beat(1,'h204,'h1200);
		beat(1,'h208,'hf0264000);
		beat(1,'h20c,1);
		beat(1,'h210,0);
		beat(1,'h1200,'h89abcdef);
		beat(2,'hf0264000,'h89abcdef);
		beat(1,'h10c,0);
		beat(1,'h110,0);
		reg_access(0,10,9);
		reg_access(0,15,1);
		reg_access(0,12,'h10000);
		reg_access(1,13,'h10000);
		reg_access(0,12,0);
		reg_access(1,9,1);
		beat(1,'h104,'h1005b400);
		beat(1,'h108,'h1234);
		beat(2,'hf005b400,'h1234);
		beat(1,'h10c,0);
		beat(1,'h110,0);
		reg_access(0,10,9);
		// A reserved header cannot become a write when prefetched after timed WAIT.
		reg_access(1,9,1);
		beat(1,'h104,'h20000005);
		beat(1,'h108,100);
		beat(1,'h10c,'h40000000);
		beat(1,'h110,0);
		reg_access(0,10,'h10b);
		for (int op=1; op<=9; op++) begin
			if (op != 4 && op != 8 && op != 9) continue;
			reg_access(1,9,1);
			beat(1,'h104,op << 28);
			beat(1,'h108,0);
			reg_access(0,10,'h10b);
		end
		$display("COPY shared-bus stalls, CPU priority, END and unsupported opcodes passed");
		$finish;
	end
endmodule
