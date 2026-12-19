// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Translations kept across privilege changes (ADR 0069). Only ROOT, FLUSH and a
// cleared ENABLE discard them. Supervisor accesses never walk or install entries.
module mmu_retain_test #(parameter integer RAM_BITS=24);
	bit clk, reset=1, root_write, ctrl_write, enter, leave, redirect;
	bit [31:0] control_value, front, data_va, walk_data;
	bit need_head, need_tail, data_access, storing, walk_accept, walk_done, walk_error;
	wire user_mode, enabled, walk_request;
	wire [31:0] root, head_pa, tail_pa, data_pa, walk_addr;
	wire [2:0] head_status, tail_status, data_status;
	int walks;
	localparam int CODE='h80001000, RW='h80003000, RO='h80004000, SPARE='h80006000;
	cons32_mmu #(.RAM_BITS(RAM_BITS)) dut(.*);
	always #5 clk=!clk;
	task automatic tick;
		@(posedge clk);
		#1;
	endtask
	task automatic privilege(input bit entering);
		if (entering) enter=1;
		else leave=1;
		tick();
		{enter,leave}=0;
	endtask
	task automatic control(input bit is_root, input int value);
		control_value=value;
		root_write=is_root;
		ctrl_write=!is_root;
		tick();
		{root_write,ctrl_write}=0;
	endtask
	task automatic accept(input int addr);
		tick();
		assert(walk_request && walk_addr==addr);
		walk_accept=1;
		tick();
		walk_accept=0;
		walks++;
		assert(!walk_request);
	endtask
	task automatic reply(input int word);
		walk_done=1;
		walk_data=word;
		tick();
		walk_done=0;
	endtask
	task automatic fill(input int leaf, input int word);
		accept('h1800);
		reply('h2001);
		accept(leaf);
		reply(word);
	endtask
	// Load the code page, the read-only page and the read-write page.
	task automatic warm;
		front=CODE;
		need_head=1;
		fill('h2004,'h300b);
		need_head=0;
		data_access=1;
		data_va=RO;
		fill('h2010,'h4003);
		data_va=RW;
		fill('h200c,'h5007);
		data_access=0;
	endtask
	task automatic hits;
		need_head=1;
		data_access=1;
		repeat(3) begin
			data_va=RO;
			storing=1;
			#1 assert(data_status==3 && data_pa=='h4000);
			storing=0;
			#1 assert(data_status==0 && head_status==0 && head_pa=='h3000);
			data_va=RW;
			storing=1;
			#1 assert(data_status==0 && data_pa=='h5000 && !walk_request);
			tick();
		end
		{need_head,data_access,storing}=0;
	endtask
	task automatic supervisor;
		privilege(0);
		assert(!user_mode);
		{need_head,data_access,storing}=3'b111;
		for (int i=0; i<3; i++) begin
			data_va=i==0 ? RO : i==1 ? SPARE : RW;
			front=data_va;
			tick();
			assert(data_status==0 && data_pa==data_va && head_pa==front && !walk_request);
		end
		{need_head,data_access,storing}=0;
		front=CODE;
	endtask
	task automatic round_trip;
		control(0,1);
		control(1,'h1000);
		privilege(1);
		warm();
		assert(walks==6);
		supervisor();
		control(0,1);
		privilege(1);
		hits();
		data_access=1;
		data_va=SPARE;
		#1 assert(data_status==1);
		fill('h2018,0);
		assert(data_status==2 && walks==8);
		data_access=0;
		$display("PASS MMU kept code and data entries through leave, CTRL=1 and ENTER with 0 walks");
		$display("PASS MMU denied a user store on a kept read-only entry and installed nothing for the supervisor");
	endtask
	// A read accepted before a privilege change is drained and never installed.
	task automatic stale;
		data_access=1;
		data_va='h80007000;
		accept('h1800);
		reply('h2001);
		accept('h201c);
		data_access=0;
		privilege(0);
		privilege(1);
		reply('h6007);
		data_access=1;
		#1 assert(data_status==1 && user_mode);
		fill('h201c,'h6007);
		assert(data_status==0 && data_pa=='h6000);
		data_access=0;
		hits();
		$display("PASS MMU drained a leaf read across leave and ENTER without installing it");
	endtask
	task automatic forgotten(input bit is_root, input int value);
		int prior;
		privilege(0);
		control(is_root,value);
		if (!value[0] && !is_root) control(0,1);
		privilege(1);
		need_head=1;
		data_access=1;
		data_va=RW;
		#1 assert(user_mode && head_status==1 && data_status==1);
		{need_head,data_access}=0;
		prior=walks;
		warm();
		assert(walks==prior+6);
		hits();
	endtask
	initial begin
		tick();
		reset=0;
		round_trip();
		stale();
		forgotten(1,'h1000);
		forgotten(0,3);
		forgotten(0,0);
		$display("PASS MMU refilled after ROOT, FLUSH and ENABLE clear (%0d walk reads)", walks);
		$finish;
	end
endmodule
