// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module icache_test;
	bit clk, reset=1, flush, arriving, bus_error, admitted, wide;
	bit [31:0] front, next_npc, bus_addr, snoop_addr, external_addr, external_length;
	bit [127:0] refill_data;
	bit [3:0] refill_mask;
	bit snoop,external_write;
	wire [31:0] first,second;
	wire [7:0] dispatch_opcode;
	wire [15:0] slot=front[1] ? first[31:16] : first[15:0];
	always @(negedge clk) if (!reset && queued!=0 && !first_error)
		assert(dispatch_opcode==(slot[7:0]==8'hfe ? slot[15:8] : slot[7:0]));
	wire first_error,second_error;
	wire [1:0] queued;
	wire [31:0] tail={front[31:2],2'b0}+4;
	cons32_icache dut(.*);
	always #5 clk=!clk;
	task automatic tick;
		@(posedge clk);
		#1;
	endtask
	task automatic look(input int pc);
		next_npc=pc;
		tick();
		front=pc;
		#1;
	endtask
	task automatic load(input int pc, input int value, input bit [3:0] lanes=15);
		arriving=1;
		bus_addr=pc;
		refill_mask=lanes;
		for (int i=0;i<4;i++) refill_data[32*i+:32]=value+i;
		look(pc);
		arriving=0;
	endtask
	initial begin
		tick();
		reset=0;
		load('h100,100);
		assert(queued==2 && first==100 && second==101);
		look('h10a);
		assert(queued==2 && first==102 && second==103);
		load('h500,500);
		look('h100);
		assert(queued==2 && first==100);
		admitted=1;
		tick();
		admitted=0;
		load('h900,900);
		look('h500);
		assert(queued==0);
		look('h100);
		assert(queued==2 && first==100);
		// The old design lost both lines on an unrelated stack write.
		snoop_addr='hd04;
		snoop=1;
		tick();
		assert(queued==2);
		snoop_addr='h104;
		tick();
		snoop=0;
		assert(queued==0);
		look('h900);
		assert(queued==2 && first==900);
		$display("PASS two resident tags, LRU replacement, tag-checked store snoops");

		load('h3fc,40);
		assert(queued==1 && first==43);
		load('h400,50);
		look('h3fe);
		assert(queued==2 && first==43 && second==50);
		external_addr='h800;
		external_length=16;
		external_write=1;
		tick();
		assert(queued==2);
		external_addr='h400;
		tick();
		external_write=0;
		assert(queued==1 && first==43);
		look('h400);
		assert(queued==0);
		load('h400,60,1);
		assert(queued==1 && first==60);
		load('h404,70,2);
		look('h400);
		assert(queued==2 && first==60 && second==71);
		flush=1;
		load('h408,80,4);
		flush=0;
		assert(queued==0);
		bus_error=1;
		load('h408,90);
		bus_error=0;
		assert(first_error);
		flush=1;
		tick();
		assert(!first_error && queued==0);
		$display("PASS set wrap, DMA aliases, partial line merge, redirect and precise poison");
		$finish;
	end
endmodule
