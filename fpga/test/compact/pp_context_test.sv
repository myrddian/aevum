// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Dependent TEX.REG, simultaneous FETCH and REMAP to R15, carry R8 across
// iterations. A younger fault must leave the sampler available to older groups.
module pp_context_test;
	import v2_review_pkg::*;
	bit clk, reset=1;
	always #5 clk=!clk;
	issue_fwd_t issue_fwd;
	shade_fwd_t shade_fwd;
	local_fwd_t local_fwd;
	local_rev_t local_rev;
	demand_fwd_t demand_fwd;
	demand_rev_t demand_rev;
	vr_pp pp (.*);

	`ifdef PP_EIGHT
	localparam int GROUPS=8;
	`else
	localparam int GROUPS=12;
	`endif
	int cycle, issued, retired, requests, replies, writes, pairs, bubbles, blocked, conflicts;
	int begin_at, bytes, ring[0:127], due[0:127];
	bit broken, fault_seen, writing;
	bit probing, skipped, early;
	always @(posedge clk) begin
		if (reset) begin
			skipped <= 0;
			early <= 0;
		end else if (probing && pp.engine.t_start) begin
			// R8 must be produced before PC 1. A LIN after a gap and
			// REG after an unrelated TEX may both issue speculatively.
			case (pp.engine.t_pc)
				1: assert(pp.engine.group_pc[0] == 1);
				3: skipped <= pp.engine.group_pc[0] == 1;
				4: early <= pp.engine.group_pc[0] == 3;
				default: $fatal(1,"unexpected speculative request");
			endcase
		end
	end
	wire pending = replies < requests && due[replies] <= cycle && cycle%5!=0;
	assign demand_rev.ready = cycle%9>2;
	assign demand_rev.done = pending;
	assign demand_rev.fault = pending && broken && replies==2;
	assign demand_rev.data = ring[replies];
	assign local_rev.ready = cycle%11>4;
	assign local_rev.done = writing;
	assign local_rev.fault = 0;
	assign local_rev.data = 0;

	always @(posedge clk) begin
		cycle <= cycle+1;
		if (reset) begin
			requests<=0;
			replies<=0;
			issued<=0;
			retired<=0;
			writes<=0;
			writing<=0;
			fault_seen<=0;
			pairs<=0;
			bubbles<=0;
			conflicts<=0;
			blocked<=0;
		end else begin
			if (issue_fwd.valid && issue_fwd.op==1 && shade_fwd.ready) issued<=issued+1;
			if (pp.engine.w_valid) pairs<=pairs+1;
			if (pp.engine.t_read) conflicts<=conflicts+1;
			if (pp.engine.texture_mode && !pp.engine.i_start) bubbles<=bubbles+1;
			if (demand_fwd.valid && !demand_rev.ready) blocked<=blocked+1;
			if (demand_fwd.valid && demand_rev.ready) begin
				assert(demand_fwd.mask==15 && requests<127);
				for (int j=0;j<4;j++) begin
					assert(demand_fwd.address[24*j+:24]>='h2000 && demand_fwd.address[24*j+:24]<'h2040);
					ring[requests][j*8+:8]<=demand_fwd.address[j*24+:8];
				end
				due[requests]<=cycle+25;
				requests<=requests+1;
			end
			if (pending) replies<=replies+1;
			writing<=local_fwd.valid && local_rev.ready;
			if (local_fwd.valid && local_rev.ready) begin
				assert(local_fwd.mask==15 && local_fwd.payload[13:0]==writes);
				for (int j=0;j<4;j++)
					assert(local_fwd.payload[32+8*j+:8]==writes*4+j+12)
						else $fatal(1,"group %d data %h",writes,local_fwd.payload[63:32]);
				writes<=writes+1;
			end
			if (shade_fwd.done) begin
				assert(!fault_seen && shade_fwd.fault==(broken && retired==2));
				fault_seen<=shade_fwd.fault;
				retired<=retired+1;
			end
		end
	end

	task automatic cfg(input logic [8:0] addr, input logic [31:0] value);
		issue_fwd={1'b1,2'd0,1'b0,addr,value};
		do @(posedge clk); while(!shade_fwd.ready);
		@(negedge clk);
		issue_fwd='0;
	endtask

	task automatic run(input bit fail);
		broken=fail;
		reset=1;
		issue_fwd='0;
		repeat(5) @(negedge clk);
		reset=0;
		cfg(64,'h2000);
		cfg(65,'h10040);
		cfg(66,64);
		cfg(67,'h203);
		cfg(16,0);
		for (int j=0;j<16;j++)
			cfg(256+j,'h05040302+j*'h04040404);
		cfg(28,5);
		cfg(29,1);
		cfg(32,'h80);
		cfg(33,'h54000000); // LDX R8
		cfg(34,0);
		cfg(35,'h60000003);
		cfg(36,'h1f0006c0); // TEX.REG R15, S0, R8, R0
		cfg(37,'h4bf80000); // REMAP R15, R15, T0
		cfg(38,'hc0);
		cfg(39,'h04780001); // ADD R8, R15, 1
		cfg(40,0);
		cfg(41,'h64000000);
		cfg(42,'h40);
		cfg(43,'h68000000);
		begin_at=cycle;
		for (int j=0;j<GROUPS;j++) begin
			issue_fwd={1'b1,2'd1,8'(j),12'd0,4'hf,14'(j),4'd5};
			do @(posedge clk); while(!shade_fwd.ready);
			@(negedge clk);
		end
		issue_fwd='0;
		wait(retired==(fail ? 3 : GROUPS));
		assert(writes==(fail ? 2 : GROUPS));
		if (!fail) assert(requests==4*GROUPS && pairs==15*GROUPS);
		$display("PASS groups=%0d fault=%b cycles=%0d pairs=%0d vectors=%0d idle=%0d REG=%0d stalls=%0d",
			GROUPS,fail,cycle-begin_at,pairs,requests,bubbles,conflicts,blocked);
		repeat(50) @(negedge clk);
		assert(retired==(fail ? 3 : GROUPS));
	endtask

	task automatic lookahead;
		broken=0;
		probing=1;
		reset=1;
		repeat(5) @(negedge clk);
		reset=0;
		cfg(64,'h2000);
		cfg(65,'h10040);
		cfg(66,64);
		cfg(67,'h203);
		cfg(28,5);
		cfg(29,1);
		cfg(32,'h80);
		cfg(33,'h54000000); // LDX R8
		cfg(34,'h1f000600); // TEX.REG R15, S0, R8, R0
		cfg(35,0);
		cfg(36,0);
		cfg(37,0);
		cfg(38,'h1c000400); // TEX.LIN R14, S0
		cfg(39,0);
		cfg(40,'h1f0006c0);
		cfg(41,'h0478000c); // TEX.REG R15 and ADD R8, R15, 12
		cfg(42,'h40);
		cfg(43,'h68000000);
		issue_fwd={1'b1,2'd1,8'd0,12'd0,4'hf,14'd0,4'd5};
		do @(posedge clk); while(!shade_fwd.ready);
		@(negedge clk);
		issue_fwd='0;
		wait(retired==1);
		assert(writes==1 && skipped && early && requests==3 && pairs==6);
		$display("PASS register producer, two-pair LIN and independent REG lookahead");
	endtask

	initial begin
		run(0);
		run(1);
		lookahead();
		$finish;
	end
	initial #100000 $fatal(1,"context timeout %0d writes %0d requests %0d replies",writes,requests,replies);
endmodule
