// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Physical table traffic under backpressure and across protection changes.
module mmu_test #(parameter integer RAM_BITS=24);
	bit clk, reset=1, root_write, ctrl_write, enter, leave, redirect;
	bit [31:0] control_value, front, data_va, walk_data;
	bit need_head, need_tail, data_access, storing, walk_accept, walk_done, walk_error;
	wire user_mode, enabled, walk_request;
	wire [31:0] root, head_pa, tail_pa, data_pa, walk_addr;
	wire [2:0] head_status, tail_status, data_status;
	cons32_mmu #(.RAM_BITS(RAM_BITS)) dut(.*);
	always #5 clk=!clk;
	task automatic tick;
		@(posedge clk);
		#1;
	endtask
	task automatic controls;
		assert(!enabled && !user_mode);
		enter=1;
		tick();
		enter=0;
		assert(!user_mode && !walk_request);
		ctrl_write=1;
		control_value='hfffffffd;
		tick();
		assert(enabled && !user_mode);
		control_value=2;
		tick();
		assert(!enabled && !user_mode);
		control_value=3;
		tick();
		ctrl_write=0;
		assert(enabled && !user_mode);
		$display("PASS MMU disabled entry, enable, disable and flush");
	endtask
	task automatic switch_to(input int addr);
		control_value=addr;
		root_write=1;
		tick();
		root_write=0;
		enter=1;
		tick();
		enter=0;
		assert(user_mode && root==addr);
	endtask
	task automatic accept(input int addr);
		repeat(3) begin
			assert(walk_request && walk_addr==addr);
			tick();
		end
		walk_accept=1;
		tick();
		walk_accept=0;
		repeat(4) begin
			assert(!walk_request);
			tick();
		end
	endtask
	task automatic reply(input int word, input bit fault=0);
		walk_done=1;
		walk_error=fault;
		walk_data=word;
		tick();
		walk_done=0;
		walk_error=0;
	endtask
	task automatic simultaneous;
		front='h80001ffe;
		data_va='hf005a005;
		tick();
		assert(!user_mode && head_pa==front && data_pa==data_va && data_status==0);
		switch_to('h1000);
		need_head=1;
		data_access=1;
		tick();
		accept('h1f00);
		reply('h2001);
		accept('h2168);
		reply('h3003);
		assert(data_pa=='h3005 && data_status==0 && head_status==1);
		storing=1;
		tick();
		assert(data_status==3);
		data_access=0;
		storing=0;
		accept('h1800);
		reply('h4001);
		accept('h4004);
		reply('h500b);
		assert(head_pa=='h5ffe && head_status==0 && tail_status==1);
		need_head=0;
		need_tail=1;
		tick();
		accept('h1800);
		reply('h4001);
		accept('h4008);
		reply('h900b);
		need_tail=0;
		assert(tail_pa=='h9000 && tail_status==0 && head_pa=='h5ffe);
		$display("PASS stalled MMU data priority, write permission on a hit and disjoint instruction pages");
	endtask
	task automatic canceled;
		front='h10000000;
		need_head=1;
		tick();
		accept('h1100);
		redirect=1;
		tick();
		redirect=0;
		reply(0,1);
		assert(head_status==1);
		tick();
		accept('h1100);
		reply('h8001);
		accept('h8000);
		leave=1;
		tick();
		leave=0;
		need_head=0;
		switch_to('h6000);
		need_head=1;
		repeat(3) begin tick(); assert(!walk_request); end
		reply('h700b);
		assert(head_status==1 && data_status==1);
		tick();
		accept('h6100);
		reply('ha001);
		accept('ha000);
		reply('hb00b);
		assert(head_status==0 && head_pa=='hb000);
		root_write=1;
		ctrl_write=1;
		control_value='h2002;
		tick();
		root_write=0;
		ctrl_write=0;
		assert(enabled && root=='h6000 && head_status==0 && !walk_request);
		$display("PASS wrong-path error dropped, delayed old leaf drained, root isolated, same VA remapped");
	endtask
	task automatic bounds;
		data_va='hffffffff;
		data_access=1;
		tick();
		accept('h6ffc);
		reply(1<<RAM_BITS | 1);
		assert(data_status==4);
		data_va='hffffefff;
		tick();
		accept('h6ffc);
		reply('h7001);
		accept('h7ff8);
		reply(0,1);
		assert(data_status==5);
		data_va='hfffffffe;
		leave=1;
		tick();
		leave=0;
		switch_to('h6001);
		tick();
		assert(data_status==4 && head_status==4 && !walk_request);
		leave=1;
		tick();
		leave=0;
		switch_to(1<<RAM_BITS);
		tick();
		assert(data_status==4 && !walk_request);
		reset=1;
		tick();
		assert(!enabled && !user_mode && root==0 && !walk_request && data_pa==data_va);
		$display("PASS MMU root bounds, invalid physical directory, leaf bus error and reset");
	endtask
	initial begin
		tick();
		reset=0;
		controls();
		simultaneous();
		canceled();
		bounds();
		$finish;
	end
endmodule
