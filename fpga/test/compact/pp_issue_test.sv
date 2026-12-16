// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Exercise the PP at its ports. Count rising edges after group acceptance
// through the first valid result. The consumer may stall independently.
module pp_issue_test;
	bit clk, reset=1;
	always #5 clk=!clk;
	bit cfg_we, start, req_ready, rsp_valid, rsp_fault, out_ready;
	logic [6:0] cfg_addr;
	logic [31:0] cfg_data;
	logic [7:0] group_x;
	logic [11:0] row_y;
	logic [3:0] active, last_pc, rsp_present;
	logic [31:0] dst;
	logic [63:0] rsp_data;
	wire idle, req_valid, out_valid, out_fault;
	wire [1:0] req_kind;
	wire [2:0] req_slot;
	wire [3:0] req_mask, out_mask;
	wire [95:0] req_offset;
	wire [31:0] out_data;
	cons32_pp pp (.table_index(),.table_data(32'd0),.vector_mode(1'b0),.texture_mode(1'b0),.*);

	function automatic logic [31:0] imm(input logic [5:0] op, input logic [2:0] rd, ra,
		input logic [15:0] value);
		return {op,rd,ra,1'b1,3'd0,value};
	endfunction

	function automatic logic [31:0] regop(input logic [5:0] op, input logic [2:0] rd, ra, rb);
		return {op,rd,ra,1'b0,rb,16'd0};
	endfunction

	task automatic config_word(input logic [6:0] addr, input logic [31:0] data);
		assert(idle);
		cfg_addr=addr;
		cfg_data=data;
		cfg_we=1;
		@(negedge clk);
		cfg_we=0;
	endtask

	task automatic pair(input int idx, input logic [31:0] alu, input logic [31:0] fetch=0);
		config_word(32+idx*2,fetch);
		config_word(33+idx*2,alu);
	endtask

	task automatic launch(input logic [3:0] last);
		assert(idle && !out_valid);
		last_pc=last;
		start=1;
		@(negedge clk);
		start=0;
		last_pc=0;
		assert(!idle);
	endtask

	task automatic result(input int clocks, input logic [31:0] data, input logic [3:0] mask,
		input bit fault=0);
		int elapsed;
		elapsed=0;
		while (!out_valid) begin
			assert(!idle && !req_valid);
			@(negedge clk);
			elapsed++;
		end
		assert(elapsed==clocks) else $fatal(1,"expected %0d clocks, got %0d",clocks,elapsed);
		repeat(4) begin
			assert(out_valid && !idle && out_fault==fault && out_mask==mask);
			if (!fault) assert(out_data==data) else $fatal(1,"expected %h, got %h",data,out_data);
			@(negedge clk);
		end
		out_ready=1;
		@(negedge clk);
		out_ready=0;
		assert(idle && !out_valid);
	endtask

	task automatic arithmetic;
		// LDX, LDU, ADD register, ADD immediate, CMPLT and OUT.
		// x=8..11. Only the first two pixels pass the predicate.
		config_word(17,32'd50);
		pair(0,regop(21,1,0,0));
		pair(1,imm(20,2,0,17));
		pair(2,regop(1,3,1,2));
		pair(3,imm(1,4,3,3));
		pair(4,imm(14,0,4,63));
		pair(5,regop(23,0,4,0));
		launch(5);
		result(19,32'hddcc3e3d,3);
		// Same program with a changed uniform exercises repeated launches.
		config_word(17,32'd40);
		launch(5);
		result(19,32'h36353433,15);
		// Execute the whole store, including PC=15, with dependent writes.
		pair(0,imm(19,5,0,1));
		for (int i=1;i<15;i++) pair(i,imm(1,5,5,i));
		pair(15,regop(23,0,5,0));
		launch(15);
		result(48,32'h6a6a6a6a,15);
		// A one-pair group cannot see the preceding group's R5.
		pair(0,regop(23,0,5,0));
		launch(0);
		result(3,0,15);
		$display("PASS PP prefetch, 3-clock ALU, 4-clock uniform, predicates, PC 15 and restart");
	endtask

	task automatic remap(input bit fault);
		// Read a just-written register as the remap index. Delay both
		// request and response, then consume the result at the next PC.
		pair(0,regop(21,1,0,0));
		pair(1,imm(18,2,1,2));
		pair(2,regop(23,0,2,0));
		launch(2);
		repeat(6) @(negedge clk);
		repeat(4) begin
			assert(req_valid && req_kind==2 && req_slot==2 && req_mask==15);
			assert(req_offset=={24'd11,24'd10,24'd9,24'd8});
			@(negedge clk);
		end
		req_ready=1;
		@(negedge clk);
		req_ready=0;
		repeat(3) begin
			assert(!idle && !req_valid && !out_valid);
			@(negedge clk);
		end
		rsp_present=15;
		rsp_data=64'h0011002200330044;
		rsp_valid=1;
		rsp_fault=fault;
		@(negedge clk);
		rsp_valid=0;
		rsp_fault=0;
		if (fault) result(0,0,0,1);
		else result(4,32'h11223344,15);
	endtask

	// Positive and negative single-period crossings use the short path.
	// A distant active lane must fall back to the full signed remainder.
	task automatic wrapped(input int x, y, input bit distant);
		int clocks, sx, sy;
		config_word(22,x<<16);
		config_word(23,y<<16);
		launch(0);
		clocks=0;
		while(!req_valid) begin
			@(negedge clk);
			clocks++;
		end
		assert(req_kind==0 && req_slot==0 && req_mask==15);
		assert(distant ? clocks>=35 : clocks<35);
		for(int lane=0;lane<4;lane++) begin
			sx=(x+lane)%320;
			sy=y%180;
			if(sx<0) sx+=320;
			if(sy<0) sy+=180;
			assert(req_offset[24*lane+:24]==sy*320+sx);
		end
		req_ready=1;
		@(negedge clk);
		req_ready=0;
		rsp_data=64'h0011002200330044;
		rsp_present=15;
		rsp_valid=1;
		@(negedge clk);
		rsp_valid=0;
		result(1,32'h11223344,15);
	endtask

	// Compare the same x + 6 sum with and without two loop levels.
	task automatic loops;
		config_word(28,7);
		pair(0,regop(21,7,0,0),32'h80);
		for (int i=1;i<=6;i++) pair(i,imm(1,7,7,1),32'hc0);
		pair(7,regop(23,0,7,0),32'h40);
		launch(7);
		result(24,32'h09080706,15);
		config_word(28,6);
		pair(0,regop(21,7,0,0),32'h80);
		pair(1,32'h60000001);
		pair(2,32'h60000002);
		pair(3,imm(1,7,7,1),32'hc0);
		pair(4,32'h64000000);
		pair(5,32'h64000000);
		pair(6,regop(23,0,7,0),32'h40);
		launch(6);
		result(35,32'h09080706,15);
		// A back edge at PC 255 wins over fall-through on iterations 1 to 255.
		config_word(28,255);
		pair(0,imm(19,7,0,7),32'h80);
		for (int i=1;i<252;i++) pair(i%16,0);
		pair(12,32'h600000ff);
		pair(13,imm(1,7,7,1),32'hc0);
		pair(14,regop(23,0,7,0),32'h40);
		pair(15,32'h64000000);
		launch(15);
		result(2549,32'h07070707,15);
		$display("PASS nested and unrolled sums, R15, 256 iterations and ENDREP at PC 255");
	endtask

	task automatic check_wrap;
		group_x=0;
		config_word(64,(179<<16)|319);
		config_word(65,32'h03000140);
		config_word(18,65536);
		config_word(19,0);
		config_word(20,0);
		config_word(21,0);
		pair(0,regop(23,0,0,0),32'h10800000);
		wrapped(318,180,0);
		wrapped(-320,-180,0);
		wrapped(-1,359,0);
		wrapped(637,2,1);
		wrapped(-32768,32767,1);
		$display("PASS PP signed near wrap, mixed lanes, exact multiples and divider fallback");
	endtask

	initial begin
		group_x=2;
		row_y=0;
		active=15;
		dst=32'hddccbbaa;
		repeat(3) @(negedge clk);
		reset=0;
		@(negedge clk);
		arithmetic();
		// Read the destination in the FETCH slot, consume it in ALU.
		pair(0,imm(1,2,1,1),32'h42000000);
		pair(1,regop(23,0,2,0));
		launch(1);
		result(7,32'hdecdbcab,15);
		remap(1);
		remap(0);
		launch(2);
		repeat(6) @(negedge clk);
		assert(req_valid);
		reset=1;
		@(negedge clk);
		reset=0;
		assert(idle && !req_valid && !out_valid);
		remap(0);
		$display("PASS paired DST, dependent REMAP, stalled buses, fault retirement and reset");
		check_wrap();
		loops();
		$finish;
	end
	initial #60000 $fatal(1,"PP issue timeout");
endmodule
