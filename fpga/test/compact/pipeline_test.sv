// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module pipeline_test;
	import v2_review_pkg::*;
	bit clk, reset=1;
	always #5 clk=!clk;

	host_fwd_t host_fwd;
	write_data_fwd_t write_data_fwd;
	editing_fwd_t editing_fwd;
	wire editing_rev_initialized, editing_rev_ready, editing_rev_copying;
	wire [31:0] editing_rev_data;
	dispatch_fwd_t dispatch_fwd;
	dispatch_rev_t dispatch_rev;
	validation_fwd_t validation_fwd;
	issue_fwd_t issue_fwd;
	shade_fwd_t shade_fwd;
	copy_fwd_t copy_fwd;
	vr_cp cp (.*);
	local_fwd_t local_fwd;
	local_rev_t local_rev;
	local_copy_fwd_t local_copy_fwd;
	local_copy_rev_t local_copy_rev;
	scrub_fwd_t scrub_fwd;
	read_data_fwd_t read_data_fwd;
	fill_fwd_t fill_fwd;
	fill_rev_t fill_rev;
	cache_fwd_t cache_fwd;
	demand_fwd_t demand_fwd;
	demand_rev_t demand_rev;
	assign demand_fwd = '0;
	vr_scratch scratch (.*);

	task automatic issue_test;
		issue_fwd_t held;
		int count;
		// Cleared descriptors and a single END. A cancel discards the queued
		// set, so a permit cannot start it. The retry reports the frame pair.
		dispatch_fwd.commit=1;
		@(negedge clk);
		dispatch_fwd.commit=0;
		dispatch_fwd.cancel=1;
		@(negedge clk);
		dispatch_fwd.cancel=0;
		dispatch_fwd.permit=1;
		@(negedge clk);
		dispatch_fwd.permit=0;
		repeat(5) begin
			@(negedge clk);
			assert(!dispatch_rev.running && !issue_fwd.valid && validation_fwd=='0);
		end
		dispatch_fwd.commit=1;
		@(negedge clk);
		dispatch_fwd.commit=0;
		assert(!dispatch_rev.running && validation_fwd=='0);
		dispatch_fwd.permit=1;
		@(negedge clk);
		dispatch_fwd.permit=0;
		for (int k=0;k<3;k++) begin
			wait(validation_fwd.event_kind==1);
			assert(validation_fwd.data==0);
			@(negedge clk);
		end
		wait(issue_fwd.valid);
		@(negedge clk);
		held=issue_fwd;
		copy_fwd.ready=1;
		repeat(20) begin
			@(negedge clk);
			assert(issue_fwd==held && !dispatch_rev.complete);
		end
		count=0;
		while(count<27) begin
			assert(!dispatch_rev.complete);
			shade_fwd.ready=!shade_fwd.ready;
			if (shade_fwd.ready && issue_fwd.valid) begin
				assert(issue_fwd.op==0 && issue_fwd.payload[40:32]==count);
				count++;
			end
			@(negedge clk);
		end
		shade_fwd.ready=0;
		wait(issue_fwd.valid);
		@(negedge clk);
		held=issue_fwd;
		assert(held.op==0 && held.payload[40:32]==27);
		repeat(60) begin
			assert(issue_fwd==held && dispatch_rev.running && !dispatch_rev.complete);
			@(negedge clk);
		end
		shade_fwd.ready=1;
		@(negedge clk);
		repeat(4) begin
			assert(!issue_fwd.valid && dispatch_rev.complete && dispatch_rev.running);
			@(negedge clk);
		end
		dispatch_fwd.retire_ready=1;
		@(negedge clk);
		assert(!dispatch_rev.running && !dispatch_rev.failed);
		$display("PASS CP COMMIT cancel/retry, run-time frame pair and 28 ordered configuration words with backpressure");
	endtask

	task automatic store(input bit map, input logic [3:0] be, input int data);
		local_copy_fwd={1'b1,1'b0,map,14'b0,be,data};
		@(posedge clk);
		assert(local_copy_rev.ready);
		@(negedge clk);
		local_copy_fwd='0;
		// A map store retires on the edge that merges the old halfword.
		do @(posedge clk); while (!local_copy_rev.done);
		assert(!local_copy_rev.fault);
		@(negedge clk);
	endtask

	task automatic scratch_test;
		store(0,15,'h12345678);
		store(1,15,'habcd1234);
		store(1,5,'h00560078);
		// First claim clears the rest of the line. Wait for the input port
		// before launching the parallel pair on the same edge.
		while (!local_rev.ready) @(negedge clk);
		// A PP row and blitter map read can share the acceptance edge.
		local_fwd={1'b1,2'd2,4'hf,64'b0};
		local_copy_fwd={1'b1,2'd1,14'b0,4'd0,32'd0};
		@(posedge clk);
		assert(local_rev.ready && local_copy_rev.ready);
		@(negedge clk);
		local_fwd='0;
		local_copy_fwd='0;
		assert(!local_rev.done && !local_copy_rev.done);
		@(negedge clk);
		assert(local_rev.done && !local_rev.fault && local_rev.data=='h12345678);
		assert(local_copy_rev.done && !local_copy_rev.fault && local_copy_rev.data=='hab561278);
		@(negedge clk);
		assert(!local_rev.done && !local_copy_rev.done);
		$display("PASS parallel TRAM reads and masked map write with registered addresses");
	endtask

	initial begin
		host_fwd='0;
		write_data_fwd='0;
		editing_fwd='0;
		dispatch_fwd='0;
		shade_fwd='0;
		copy_fwd='0;
		local_fwd='0;
		local_copy_fwd='0;
		repeat(3) @(negedge clk);
		reset=0;
		wait(scrub_fwd.initialized && editing_rev_initialized);
		@(negedge clk);
		issue_test();
		scratch_test();
		$finish;
	end
	initial #300000 $fatal(1,"pipeline timeout");
endmodule
