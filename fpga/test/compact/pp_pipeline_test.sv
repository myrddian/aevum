// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Only drive the production PP buses. Accept B during A's texture miss,
// delay both response channels and check that results retire in order.
module pp_pipeline_test;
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
	int issued, retired, writes, reads;

	always @(posedge clk) begin
		if (reset) begin
			issued <= 0;
			retired <= 0;
			writes <= 0;
			reads <= 0;
		end else begin
			if (issue_fwd.valid && shade_fwd.ready && issue_fwd.op==1)
				issued <= issued+1;
			if (shade_fwd.done) begin
				assert(retired<issued);
				retired <= retired+1;
			end
			if (local_fwd.valid && local_rev.ready) begin
				assert(local_fwd.op==3);
				if (local_fwd.mask==0) reads <= reads+1;
				else writes <= writes+1;
			end
		end
	end

	task automatic cfg(input logic [8:0] addr, input logic [31:0] value);
		issue_fwd={1'b1,2'd0,1'b0,addr,value};
		do @(posedge clk); while(!shade_fwd.ready);
		@(negedge clk);
		issue_fwd='0;
	endtask

	task automatic setup;
		reset=1;
		issue_fwd='0;
		local_rev='0;
		demand_rev='0;
		repeat(3) @(negedge clk);
		reset=0;
		cfg(16,0);
		cfg(32,32'h10000000);
		cfg(33,23<<26);
		cfg(34,32'h40000000); // Stale DST outside the one-word program.
		cfg(64,32'h2000);
		cfg(65,32'h00010010);
		cfg(66,16);
		cfg(67,32'h203);
	endtask

	task automatic issue(input logic [7:0] x, input logic [13:0] band, input logic [3:0] mask);
		issue_fwd={1'b1,2'd1,x,12'd0,mask,band,4'd0};
		do @(posedge clk); while(!shade_fwd.ready);
		@(negedge clk);
		issue_fwd='0;
	endtask

	task automatic pair;
		setup();
		issue(0,14'd9,4'hf);
		issue(1,14'd10,4'h5);
		assert(issued==2 && retired==0);
		// A blocked front stage must hold B and reject configuration changes.
		issue_fwd={1'b1,2'd1,42'd0};
		repeat(4) begin
			@(negedge clk);
			assert(!shade_fwd.ready && !local_fwd.valid);
		end
		issue_fwd={1'b1,2'd0,42'd0};
		repeat(4) begin
			@(negedge clk);
			assert(!shade_fwd.ready && !local_fwd.valid);
		end
		issue_fwd='0;
	endtask

	task automatic texture(input int first, input logic [3:0] mask,
		input logic [31:0] data, input bit error);
		while(!demand_fwd.valid) @(negedge clk);
		repeat(6) begin
			assert(demand_fwd.valid && demand_fwd.mask==mask && !local_fwd.valid);
			for(int j=0;j<4;j++)
				if(mask[j]) assert(demand_fwd.address[j*24+:24]==first+j);
			@(negedge clk);
		end
		demand_rev.ready=1;
		@(negedge clk);
		demand_rev.ready=0;
		repeat(7) begin
			assert(!shade_fwd.done && !local_fwd.valid);
			if (demand_fwd.valid) begin
				assert(first=='h2000 && demand_fwd.mask==5);
				assert(demand_fwd.address[23:0]=='h2004);
			end
			@(negedge clk);
		end
		assert(demand_fwd.valid==(first=='h2000));
		demand_rev={1'b0,1'b1,error,data};
		@(negedge clk);
		demand_rev='0;
	endtask

	task automatic band_word(input int addr, input logic [3:0] mask, input logic [31:0] data,
		input bit error=0, input bit more=0);
		while(!local_fwd.valid) @(negedge clk);
		repeat(6) begin
			assert(local_fwd.valid && local_fwd.mask==mask && !shade_fwd.done);
			assert(local_fwd.payload[13:0]==addr);
			for(int j=0;j<4;j++)
				if(mask[j]) assert(local_fwd.payload[32+j*8+:8]==data[j*8+:8]);
			@(negedge clk);
		end
		local_rev.ready=1;
		@(negedge clk);
		local_rev.ready=0;
		repeat(4) begin
			assert(local_fwd.valid==more && !shade_fwd.done);
			if (more) begin
				assert(local_fwd.payload[13:0]==addr+1 && local_fwd.mask==15);
				assert(local_fwd.payload[63:32]==data+1);
			end
			@(negedge clk);
		end
		local_rev={1'b0,1'b1,error,32'd0,data};
		@(negedge clk);
		local_rev='0;
	endtask

	task automatic check_done(input bit fault);
		while(!shade_fwd.done) @(negedge clk);
		assert(shade_fwd.fault==fault);
		@(negedge clk);
		if(fault) repeat(12) begin
			assert(!local_fwd.valid && !demand_fwd.valid && !shade_fwd.done && !shade_fwd.ready);
			@(negedge clk);
		end
	endtask

	// Withhold every reply until all four groups have issued their
	// requests, then return them back to back against a stalled writer.
	task automatic batch(input bit broken);
		int offered_count;
		setup();
		offered_count=0;
		demand_rev.ready=1;
		while (offered_count<4) begin
			if (issued<4)
				issue_fwd={1'b1,2'd1,8'(issued),12'd0,4'hf,14'(issued),4'd0};
			else issue_fwd='0;
			@(posedge clk);
			if (demand_fwd.valid) begin
				assert(demand_fwd.mask==15);
				for(int j=0;j<4;j++)
					assert(demand_fwd.address[j*24+:24]=='h2000+offered_count*4+j);
				offered_count++;
			end
			@(negedge clk);
		end
		issue_fwd='0;
		assert(issued==4 && !retired && !writes);
		for(int i=0;i<4;i++) begin
			demand_rev={1'b0,1'b1,broken && i==2,32'h01020304+i};
			@(negedge clk);
		end
		demand_rev='0;
		for(int i=0;i<(broken ? 2 : 4);i++) begin
			band_word(i,15,32'h01020304+i,0,i<(broken ? 1 : 3));
			check_done(0);
		end
		if (broken) check_done(1);
		assert(writes==(broken ? 2 : 4));
	endtask

	initial begin
		batch(0);
		batch(1);
		$display("PASS four managed groups outstanding, ordered returns, stalled writer and third-group fault");
		pair();
		texture('h2000,15,'h12345678,0);
		band_word(9,15,'h12345678);
		check_done(0);
		texture('h2004,5,'h11223344,0);
		band_word(10,5,'h11223344);
		check_done(0);
		assert(retired==2 && reads==0 && writes==2);
		cfg(32,32'h40000000);
		issue(1,10,15);
		band_word(10,0,'h12225644);
		band_word(10,15,'h12225644);
		check_done(0);
		assert(reads==1 && writes==3);
		pair();
		texture('h2000,15,0,1);
		check_done(1);
		assert(retired==1 && writes==0);
		pair();
		texture('h2000,15,'h88776655,0);
		band_word(9,15,'h88776655,1);
		check_done(1);
		assert(retired==1 && writes==1);
		pair();
		setup();
		assert(!shade_fwd.done && !local_fwd.valid && !demand_fwd.valid);
		$display("PASS PP overlapping groups, masked writes, DST, stalled ports, fault flush and reset");
		$finish;
	end
	initial #100000 $fatal(1,"pipeline timeout");
endmodule
