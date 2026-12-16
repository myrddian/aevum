// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Submit a draw through MMIO and inject a terminal engine reply.
module engine_fault_test;
	import v2_review_pkg::*;
	bit clk, reset=1, blank;
	always #5 clk=!clk;
	guest_fwd_t guest_fwd;
	guest_rev_t guest_rev;
	timebase_fwd_t timebase_fwd;
	timebase_rev_t timebase_rev;
	host_fwd_t host_fwd;
	write_data_fwd_t write_data_fwd;
	editing_fwd_t editing_fwd;
	wire copper_bus_fwd_request, copper_bus_fwd_commit_io;
	compose_bus_fwd_t compose_bus_fwd;
	palette_bus_fwd_t palette_bus_fwd;
	blank_fwd_t blank_fwd;
	apply_fwd_t apply_fwd;
	view_fwd_t view_fwd;
	dispatch_fwd_t dispatch_fwd;
	dispatch_rev_t dispatch_rev;
	validation_fwd_t validation_fwd;
	upload_fwd_t upload_fwd;
	protection_rev_t protection_rev;
	wire editing_rev_initialized, editing_rev_ready;
	wire [31:0] editing_rev_data;
	shade_fwd_t shade_fwd;
	copy_fwd_t copy_fwd;
	issue_fwd_t issue_fwd;
	vr_cp cp (.*);
	vr_control control (
		.download_fwd(),.download_rev('0),.download_busy(),
		.*,
		.copper_bus_rev_initialized(1'b1), .copper_bus_rev_locked(1'b0), .copper_bus_rev_data('0),
		.compose_bus_rev_initialized(1'b1), .compose_bus_rev_data('0), .palette_bus_rev('1),
		.scrub_fwd('1), .startup_fwd('1), .protection_fwd('0), .picture_fwd('0), .upload_rev(3'b110)
	);
	logic [1:0] phase;
	int starts, commits, retirements;
	assign timebase_fwd={phase==3,blank};
	always_ff @(posedge clk) begin
		if(reset) begin
			phase<=0;
			starts<=0;
			commits<=0;
			retirements<=0;
		end else begin
			phase<=phase+1'b1;
			if(timebase_rev.irq9) starts<=starts+1;
			if(dispatch_fwd.commit) commits<=commits+1;
			if(dispatch_fwd.retire_ready) begin
				assert(dispatch_rev.complete);
				if(dispatch_fwd.cancel) begin
					assert(validation_fwd.event_kind==0 && validation_fwd.data[31]);
					assert(dispatch_rev.failed==(validation_fwd.data[3:0]==10));
				end
				retirements<=retirements+1;
			end
			assert(!timebase_rev.irq10);
		end
	end

	task automatic access(input int address, value, input bit write=1, busy=0);
		guest_fwd={write ? 2'd2 : 2'd1,address,4'hf,write ? value : 0};
		do @(posedge clk); while(!guest_rev.ready);
		assert(guest_rev.error==busy && guest_rev.reason==(busy ? 4 : 0));
		if(!write) assert(guest_rev.rdata==value);
		@(negedge clk);
		guest_fwd='0;
	endtask

	task automatic initialize;
		reset=1;
		repeat(3) @(negedge clk);
		reset=0;
		wait(editing_rev_initialized);
		@(negedge clk);
		assert(!dispatch_rev.failed);
	endtask

	task automatic submit(input int width=1);
		initialize();
		// Surface 1 is one indexed VRAM row. Program 32 is all zero.
		access('hf0260044,'h10000|width);
		access('hf0260048,width);
		access('hf026004c,'h80000003);
		access('hf0264000,'h11000020); // PROG
		access('hf0264004,'h22010001); // BANDS
		access('hf0264008,1);
		access('hf026400c,'h20020000); // DRAW at (0,0)
		access('hf0264014,'h10000|width);
		access('hf0264018,'h23000000); // ENDB, then zero END
		access('hf005c304,0);
		access('hf005c30c,1);
		do @(posedge clk); while(!issue_fwd.valid || issue_fwd.op!=1);
		@(negedge clk);
		assert(starts==1 && dispatch_rev.running);
	endtask

	task automatic inject(input bit blit, input logic [1:0] offset);
		if(blit) begin
			shade_fwd.done=1;
			@(negedge clk);
			shade_fwd.done=0;
			repeat(6) begin
				do @(posedge clk); while(!issue_fwd.valid);
				assert(issue_fwd.op==3);
			end
			@(negedge clk);
		end
		// Wait at a fixed walker position and sweep all four guest phases.
		repeat(16) @(negedge clk);
		while(phase!=offset) @(negedge clk);
		assert(!dispatch_rev.complete);
		if(blit) copy_fwd=3'b011;
		else shade_fwd={3'b011,32'd0};
		@(negedge clk);
		shade_fwd='0;
		shade_fwd.ready=1;
		copy_fwd=3'b100;
		repeat(12) @(negedge clk);
		assert(dispatch_rev.failed && !dispatch_rev.running && !dispatch_rev.complete);
	endtask

	task automatic check_abort(input bit blit);
		blank=1;
		repeat(8) @(negedge clk);
		blank=0;
		access('hf005c308,'h630,0); // Inline, list error, refused
		access('hf005c314,blit ? 'h7000a : 'h6000a,0);
		access('hf005c31c,1,0);
		access('hf005c320,1,0);
		access('hf005c324,0,0);
		access('hf005c330,1,0);
		access('hf005c30c,1,1,1);
		access('hf0264000,0,1,1);
		access('hf005c0b0,1);
		access('hf005c308,'h400,0);
		access('hf005c30c,1,1,1);
		access('hf005c310,1,0);
		assert(starts==1 && commits==1 && retirements==1 && dispatch_rev.failed);
	endtask

	// Two groups are in the PP and a third is waiting at the adapter.
	// Only the oldest replies. No completion from either younger group
	// may be required to report the error and release the active list.
	task automatic queued_failure;
		submit(12);
		do @(posedge clk); while(!issue_fwd.valid);
		assert(issue_fwd.op==1 && issue_fwd.payload[41:34]==1);
		@(negedge clk);
		shade_fwd.ready=0;
		repeat(16) begin
			@(negedge clk);
			assert(issue_fwd.valid && issue_fwd.op==1 && issue_fwd.payload[41:34]==2);
			assert(!dispatch_rev.complete);
		end
		shade_fwd={3'b011,32'd0};
		@(negedge clk);
		shade_fwd='0;
		repeat(12) @(negedge clk);
		assert(dispatch_rev.failed && !dispatch_rev.running && !dispatch_rev.complete);
		check_abort(0);
		shade_fwd.ready=1;
		$display("PASS terminal PP error flushes both younger groups with no extra replies");
	endtask

	task automatic recoverable_errors;
		initialize();
		access('hf0260014,2); // Reserved frame flag
		access('hf005c30c,1);
		wait(validation_fwd.event_kind==3);
		repeat(6) @(negedge clk);
		access('hf005c308,'h430,0);
		access('hf005c314,5,0);
		access('hf0260014,0);
		access('hf0264000,'hff000000); // Unknown opcode
		access('hf005c304,0);
		access('hf005c30c,1);
		wait(retirements==1);
		@(negedge clk);
		access('hf005c308,'h630,0);
		access('hf005c314,1,0);
		access('hf0264000,'h31000020); // Explicit STORE, no descriptor fetch or issue
		access('hf005c304,0);
		access('hf005c30c,1);
		wait(retirements==2);
		@(negedge clk);
		access('hf005c308,'h630,0);
		access('hf005c314,7,0);
		access('hf0264000,0); // Replace with END and resubmit without reset
		access('hf005c304,0);
		access('hf005c30c,1);
		wait(retirements==3);
		@(negedge clk);
		access('hf005c308,'h402,0);
		access('hf005c314,0,0);
		assert(starts==3 && commits==4 && !dispatch_rev.failed);
		$display("PASS malformed descriptor and opcode, refused STORE followed by successful retry without reset");
	endtask

	initial begin
		guest_fwd='0;
		shade_fwd='0;
		shade_fwd.ready=1;
		copy_fwd=3'b100;
		for(int i=0;i<8;i++) begin
			submit();
			inject(i[2],i[1:0]);
			check_abort(i[2]);
		end
		$display("PASS terminal PP and blitter faults at all four phases, no replay or stuck submission");
		queued_failure();
		recoverable_errors();
		$finish;
	end
	initial #1000000 $fatal(1,"engine fault timeout");
endmodule
