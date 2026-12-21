// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Submit a draw through MMIO and inject a terminal engine reply. The device
// is LOST until GFX_CONTROL bit 2 is written, then runs again without reset.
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
	wire editing_rev_initialized, editing_rev_ready, editing_rev_copying;
	wire [31:0] editing_rev_data;
	shade_fwd_t shade_fwd;
	copy_fwd_t copy_fwd;
	issue_fwd_t issue_fwd;
	wire engine_reset, scan_reset;
	vr_cp cp (.*, .reset(reset || engine_reset));
	vr_control control (
		.download_fwd(),.download_rev('0),.download_busy(),
		.*,
		.copper_bus_rev_initialized(1'b1), .copper_bus_rev_locked(1'b0), .copper_bus_rev_data('0),
		.compose_bus_rev_initialized(1'b1), .compose_bus_rev_data('0), .palette_bus_rev('1),
		.scrub_fwd('1), .startup_fwd('1), .protection_fwd('0), .picture_fwd('0), .upload_rev(3'b110)
	);
	logic [1:0] phase;
	int starts, commits, retirements, alerts;
	assign timebase_fwd={phase==3,blank};
	always_ff @(posedge clk) begin
		if(reset) begin
			phase<=0;
			starts<=0;
			commits<=0;
			retirements<=0;
			alerts<=0;
		end else begin
			phase<=phase+1'b1;
			if(timebase_rev.irq9) starts<=starts+1;
			if(dispatch_fwd.commit) commits<=commits+1;
			if(dispatch_fwd.retire_ready) begin
				assert(dispatch_rev.complete);
				if(dispatch_fwd.cancel) begin
					assert(validation_fwd.event_kind==0 && validation_fwd.data[31]);
					assert(!dispatch_rev.failed);
				end
				retirements<=retirements+1;
			end
			if(timebase_rev.irq10) alerts<=alerts+1;
			assert(!scan_reset);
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
		wait_lost();
	endtask

	// FAILED rises after the error retires. The next tick resets the engines.
	task automatic wait_lost;
		wait(dispatch_rev.failed);
		assert(!dispatch_rev.complete);
		wait(engine_reset);
		@(negedge clk);
		@(negedge clk);
		assert(control.lost && !dispatch_rev.failed && !dispatch_rev.running && !dispatch_rev.complete);
	endtask

	task automatic check_abort(input bit blit);
		blank=1;
		repeat(8) @(negedge clk);
		blank=0;
		access('hf005c308,'he00,0); // Inline, list error, LOST
		access('hf005c314,blit ? 'h7000a : 'h6000a,0);
		access('hf005c31c,1,0);
		access('hf005c320,1,0);
		access('hf005c324,0,0);
		access('hf005c330,1,0);
		access('hf005c30c,1,1,1);
		// The working bank stays writable. It waits for the bank clear.
		access('hf0264000,0);
		access('hf005c0b0,1);
		access('hf005c308,'hc00,0);
		access('hf005c30c,1,1,1);
		access('hf005c310,1,0);
		assert(starts==1 && commits==1 && retirements==1 && alerts==1);
		// Acknowledge LOST and clear STOP. An END list runs and retires.
		access('hf005c304,4);
		access('hf005c308,'h400,0);
		access('hf005c30c,1);
		wait(retirements==2);
		@(negedge clk);
		access('hf005c308,'h402,0);
		access('hf005c310,2,0);
		assert(starts==2 && commits==2 && alerts==1 && !control.lost);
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
		wait_lost();
		shade_fwd.ready=1;
		check_abort(0);
		$display("PASS terminal PP error flushes both younger groups with no extra replies");
	endtask

	// Each refusal drops the frame, reports code and word index and leaves
	// the device usable. A target taller than 4096 rows or 0 wide is refused.
	task automatic refuse(input int word0, size, code);
		int target=retirements+1;
		access('hf0260044,size);
		access('hf0260048,1);
		access('hf026004c,'h80000003);
		access('hf0264000,word0);
		access('hf0264004,1);
		access('hf005c304,0);
		access('hf005c30c,1);
		wait(retirements==target);
		@(negedge clk);
		access('hf005c308,'h600,0);
		access('hf005c314,code,0);
	endtask

	task automatic recoverable_errors;
		initialize();
		refuse('h22010001,'h13880001,5); // BANDS on 5000 rows
		refuse('h22010001,'h10000,5); // BANDS on width 0
		refuse('h22010001,'h1,5); // BANDS on height 0
		refuse('hff000000,'h10001,1); // Unknown opcode
		refuse('h31000020,'h10001,7); // Explicit STORE, no descriptor fetch or issue
		access('hf0264000,0); // Replace with END and resubmit without reset
		access('hf005c304,0);
		access('hf005c30c,1);
		wait(retirements==6);
		@(negedge clk);
		access('hf005c308,'h402,0);
		access('hf005c314,0,0);
		assert(starts==6 && commits==6 && !dispatch_rev.failed && alerts==0);
		$display("PASS run-time refusal of 5000-row, zero-width and zero-height targets, opcode and STORE, then retry");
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
		$display("PASS PP and blitter faults at all four phases lose the device, refuse COMMIT and recover on acknowledge");
		queued_failure();
		recoverable_errors();
		$finish;
	end
	initial #4000000 $fatal(1,"engine fault timeout");
endmodule
