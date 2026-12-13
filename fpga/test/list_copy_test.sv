// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns/1fs
module list_copy_test;
	bit clk_mem, power_reset = 1, reset = 1, manual = 1;
	always #3.90625 clk_mem = !clk_mem;
	wire cpu_clk, initialized, ready, error;
	wire [31:0] rdata, address, write_data, readback;
	bit [12:0] list_count;
	bit [31:0] host_address, host_data;
	bit [1:0] host_command;
	bit [4:0] control;
	wire [1:0] candidate;
	wire [1:0] command = manual ? host_command : control[3] ? candidate : 0;
	wire [31:0] bus_address = address >= 32'hf0260000 ? address - 32'hf0260000 : address;
	wire clk, cs_n, ras_n, cas_n, we_n;
	wire [12:0] a;
	wire [1:0] ba;
	tri [15:0] dq;
	integer fd, cases, edges, read_refresh, write_refresh, scenario;
	bit program_write, probe;
	bit [4:0] regno;
	bit [31:0] program_data;
	wire control_write = control[0] || control[1];
	wire [2:0] refusal;
	cons32_single_sequencer dut (.clk(cpu_clk), .reset, .advance(!control[4]),
		.next_edge(32'd0), .urgent(), .timed(),
		.complete(!manual && (control[2] || ready)), .bus_fault(control[2] || error),
		.reg_read(probe), .reg_write(program_write || control_write),
		.regno(program_write || probe ? regno : 5'd9),
		.data_in(program_write ? program_data : control_write ? (control[1] ? 32'd2 : 32'd1) : rdata),
		.command(candidate), .address, .write_data, .readback, .refusal);
	cons32_sdram #(.RAM_BITS(15)) ram (.clk_mem, .power_reset, .cpu_reset(1'b0), .host_hold(1'b0),
		.rom_upload(1'b0), .external_age(1'b0), .age(2'd0), .command,
		.address(manual ? host_address : bus_address), .wdata(manual ? host_data : write_data), .lanes(4'hf),
		.aux_valid(1'b0), .aux_write(1'b0), .aux_urgent(1'b0), .aux_word('0), .aux_data('0),
		.aux_accept(), .aux_reply(), .aux_other(), .guest_edge(), .aux_q(),
		.cpu_clk, .initialized, .ready, .error, .rdata, .SDRAM_CLK(clk), .SDRAM_nCS(cs_n),
		.SDRAM_nRAS(ras_n), .SDRAM_nCAS(cas_n), .SDRAM_nWE(we_n), .SDRAM_A(a), .SDRAM_BA(ba), .SDRAM_DQ(dq));
	sdram_chip #(.CHIP(0)) chip0 (.*);
	sdram_chip #(.CHIP(1)) chip1 (.*);
	always @(posedge clk) begin
		if (!manual && {ras_n,cas_n,we_n} == 3'b001) begin
			if (command == 1) read_refresh++;
			if (command == 2) write_refresh++;
		end
	end

	task automatic host_word(input bit writing, input int addr, input int word_value);
		host_command = writing ? 2 : 1;
		host_address = addr;
		host_data = word_value;
		@(posedge cpu_clk);
		if (ready) $fatal(1,"early host reply %h",addr);
		@(posedge cpu_clk);
		if (!ready || error || (!writing && rdata !== word_value))
			$fatal(1,"host %h expected %h got %h",addr,word_value,rdata);
		@(negedge cpu_clk);
		host_command = 0;
	endtask

	task automatic check_reg(input bit [4:0] index, input int expected);
		probe = 1;
		regno = index;
		#1ps;
		if (readback !== expected) $fatal(1,"edge %d MMIO[%d] got %h expected %h",edges,index,readback,expected);
		probe = 0;
	endtask
	task automatic configure(input bit [4:0] index, input int payload);
		program_write = 1;
		regno = index;
		program_data = payload;
		@(posedge cpu_clk);
		if (refusal) $fatal(1,"config refused");
		@(negedge cpu_clk);
		program_write = 0;
		check_reg(index,payload);
	endtask

	task automatic run_edges;
		int cmd, addr, data, status, reason, fault_addr, index, copied;
		logic [33:0] reply, actual;
		do begin
			if ($fscanf(fd,"%h %h %h %h %h %h %h %h %h %h",control,cmd,addr,data,reply,
			            status,reason,fault_addr,index,copied) != 10) $fatal(1,"missing edge");
			@(posedge cpu_clk);
			if (candidate !== 2'(cmd) || (candidate != 0 && address !== addr) || (candidate == 2 && write_data !== data))
				$fatal(1,"case %d edge %d request %d:%h:%h expected %d:%h:%h",
				       scenario,edges,candidate,address,write_data,cmd,addr,data);
			actual = control[2] ? {2'b11,32'd0} : {error,ready,rdata};
			if (actual !== reply) $fatal(1,"edge %d reply %h expected %h",edges,actual,reply);
			@(negedge cpu_clk);
			check_reg(10,(reason << 8) | status);
			check_reg(14,index);
			check_reg(15,copied);
			check_reg(16,fault_addr);
			edges++;
		end while (status < 9);
		if (candidate != 0) $fatal(1,"terminal request");
	endtask

	task automatic run_case;
		int words, addr, data, other;
		if ($fscanf(fd,"%h %h",list_count,words) != 2) $fatal(1,"missing scenario");
		manual = 1;
		reset = 1;
		control = 0;
		repeat (words) begin
			if ($fscanf(fd,"%h %h",addr,data) != 2) $fatal(1,"missing initial word");
			host_word(1,addr,data);
		end
		manual = 0;
		reset = 0;
		configure(0,'h104);
		configure(1,int'(list_count));
		configure(2,'h204);
		configure(3,2);
		run_edges();
		manual = 1;
		control = 0;
		for (int i=0; i<=192; i++) begin
			if ($fscanf(fd,"%h %h",data,other) != 2) $fatal(1,"missing final memory");
			host_word(0,'h1000+4*i,data);
			host_word(0,'h4000+4*i,other);
		end
	endtask

	initial begin
		string path;
		if (!$value$plusargs("trace=%s",path)) $fatal(1,"missing trace");
		fd = $fopen(path,"r");
		if (!fd || $fscanf(fd,"%h",cases) != 1 || cases == 0) $fatal(1,"empty trace");
		repeat (5) @(negedge clk_mem);
		power_reset = 0;
		wait (initialized);
		@(negedge cpu_clk);
		for (scenario=0; scenario<cases; scenario++) run_case();
		if (!read_refresh || !write_refresh) $fatal(1,"missing refresh overlap");
		$display("%0d cases, %0d requester edges, %0d read and %0d write refresh overlaps",
		         cases,edges,read_refresh,write_refresh);
		$fclose(fd);
		$finish;
	end
endmodule
