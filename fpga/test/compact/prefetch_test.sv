// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns/1fs
module prefetch_test;
	bit clk_mem, cpu_clk, power_reset=1, aux_valid;
	always #3.90625 clk_mem=!clk_mem;
	initial begin
		#3.90625 cpu_clk=1;
		forever #15.625 cpu_clk=!cpu_clk;
	end
	wire clk, initialized, ready, error, cs_n, ras_n, cas_n, we_n;
	wire [12:0] a;
	wire [1:0] ba;
	tri [15:0] dq;
	bit [1:0] command, age;
	bit [31:0] address, wdata;
	bit [3:0] lanes;
	wire [31:0] rdata, aux_q;
	wire aux_accept, aux_reply;
	cons32_sdram #(.RAM_BITS(15),.SOUND_BITS(12),.ROM_BITS(10),.CACHE(0),
		.BUS_AGE(1),.REGISTERED_STORE(1),.PREFETCH_WORDS(4)) ram (
		.clk_mem,.cpu_clk,.power_reset,.cpu_reset(1'b0),.host_hold(1'b0),
		.rom_upload(1'b0),.external_age(1'b1),.command,.address,.lanes,.wdata,.age,
		.initialized,.ready,.error,.rdata,.aux_valid,.aux_write(1'b0),.aux_word(16'b0),
		.aux_data(32'b0),.aux_accept,.aux_reply,.aux_q,.SDRAM_CLK(clk),.SDRAM_nCS(cs_n),
		.SDRAM_nRAS(ras_n),.SDRAM_nCAS(cas_n),.SDRAM_nWE(we_n),
		.SDRAM_A(a),.SDRAM_BA(ba),.SDRAM_DQ(dq));
	sdram_chip #(.CHIP(0),.HALF_RATE(1),.RAM_BITS(16)) chip0 (.*);
	sdram_chip #(.CHIP(1),.HALF_RATE(1),.RAM_BITS(16)) chip1 (.*);
	always_ff @(posedge cpu_clk) begin
		if (!command || ready) age<=0;
		else if (age<2) age<=age+1'b1;
	end
	int hits, fills, simultaneous, pcm;
	always @(posedge clk_mem) if (initialized) begin
		assert(ram.level<=4);
		if (ram.forward) hits++;
		if (ram.ahead_issue) begin
			assert(!aux_valid && !ram.refresh && ram.target<32768);
			assert(ram.target[10:0]!=0);
			fills++;
			if (ram.forward) simultaneous++;
		end
		if (aux_reply) begin
			assert(aux_q==0);
			pcm++;
		end
	end
	task automatic access(input [1:0] op,input [31:0] addr,input [31:0] value,input [3:0] mask=15);
		@(negedge cpu_clk);
		command=op;
		address=addr;
		wdata=value;
		lanes=mask;
		do @(posedge cpu_clk); while(!ready);
		assert(!error && (op==2 || rdata==value))
			else $fatal(1,"address %h expected %h received %h",addr,value,rdata);
		#1;
		command=0;
	endtask
	task automatic copy_stream;
		int start;
		for(int i=0;i<64;i++) access(2,4*i,'h77881000+i);
		access(1,0,'h77881000);
		start=fills;
		access(1,4,'h77881001);
		repeat(50) @(posedge cpu_clk);
		assert(ram.level==4 && fills-start==4);
		for(int i=2;i<32;i++) begin
			access(1,4*i,'h77881000+i);
			access(2,4096+4*i,'h77881000+i);
		end
		assert(hits>=30 && simultaneous>0);
		// Invalidate a prefetched word with a masked store.
		repeat(40) @(posedge cpu_clk);
		assert(ram.level==4);
		access(2,132,'h00ab0000,4);
		access(1,128,'h77881020);
		access(1,132,'h77ab1021);
		// Redirect in the middle of a refill.
		access(1,4104,'h77881002);
		access(1,4108,'h77881003);
		access(2,4112,'hfedcba09);
		access(1,4112,'hfedcba09);
	endtask
	task automatic limits;
		int start;
		access(1,2036,0);
		start=fills;
		access(1,2040,0);
		repeat(40) @(posedge cpu_clk);
		assert(fills==start+1 && ram.level==1);
		access(1,2044,0);
		access(1,2048,0);
		access(1,32760,0);
		start=fills;
		access(1,32764,0);
		access(1,'hfffe0000,0);
		access(1,'hfffe0004,0);
		repeat(40) @(posedge cpu_clk);
		assert(fills==start && ram.level==0);
	endtask
	initial begin
		repeat(3) @(posedge cpu_clk);
		@(negedge clk_mem);
		power_reset=0;
		wait(initialized);
		copy_stream();
		limits();
		access(1,0,'h77881000);
		access(1,4,'h77881001);
		@(negedge clk_mem);
		aux_valid=1;
		do @(posedge clk_mem); while(!aux_accept);
		@(negedge clk_mem);
		aux_valid=0;
		access(1,8,'h77881002);
		repeat(40) @(posedge cpu_clk);
		assert(pcm==1 && ram.level==4);
		$display("PASS bounded FIFO, %0d hits, %0d concurrent refills, masked writes, ROM, stripe limits and PCM",
			hits,simultaneous);
		$finish;
	end
	initial #5000000 $fatal(1,"prefetch timeout");
endmodule
