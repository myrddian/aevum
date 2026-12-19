// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Drive the production controller through its ports. Four graphics edges per guest tick.
module dispatch_test;
	import v2_review_pkg::*;
	bit clk, reset=1;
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
	picture_fwd_t picture_fwd;
	dispatch_fwd_t dispatch_fwd;
	dispatch_rev_t dispatch_rev;
	validation_fwd_t validation_fwd;
	upload_fwd_t upload_fwd;
	upload_rev_t upload_rev;
	protection_fwd_t protection_fwd;
	protection_rev_t protection_rev;
	wire engine_reset, scan_reset;
	bit [5:0] done;
	bit pal_busy, edit_stall;
	int pal_commits;
	vr_control control (
		.download_fwd(),.download_rev('0),.download_busy(),
		.*, .editing_rev_initialized(done[2]), .editing_rev_ready(!edit_stall), .editing_rev_copying(1'b0),
		.editing_rev_data('0),
		.copper_bus_rev_initialized(done[3]), .copper_bus_rev_locked(1'b0), .copper_bus_rev_data('0),
		.compose_bus_rev_initialized(done[4]), .compose_bus_rev_data('0), .palette_bus_rev({pal_busy,done[5],32'b0}),
		.scrub_fwd(done[1]), .startup_fwd(done[0])
	);

	int pushes, disables, cancels, commits, blanks, starts, engine_resets, scan_resets, alerts;
	always @(posedge clk) if (!reset) begin
		if (palette_bus_fwd.commit_io) begin
			assert(guest_rev.ready && !guest_rev.error);
			pal_commits++;
		end
		if (upload_fwd.push) begin
			assert(guest_rev.ready && write_data_fwd.data=='hfeed1234);
			pushes++;
		end
		if (copper_bus_fwd_commit_io) begin
			assert(guest_rev.ready && host_fwd.word_index==4096 && write_data_fwd.data==0);
			disables++;
		end
		if (timebase_rev.irq6) blanks++;
		if (timebase_rev.irq9) starts++;
		if (dispatch_fwd.cancel) cancels++;
		if (dispatch_fwd.commit) commits++;
		if (engine_reset) engine_resets++;
		if (scan_reset) scan_resets++;
		if (timebase_rev.irq10 && !timebase_rev.irq6) alerts++;
	end

	task automatic slot(input bit ready, input bit blank=0, input int reason=0);
		repeat(3) @(negedge clk);
		timebase_fwd={1'b1,blank};
		#1;
		assert(guest_rev.ready==ready && guest_rev.error==(reason!=0));
		if (reason!=0) assert(guest_rev.reason==reason[2:0]);
		assert(!dispatch_fwd.commit && !dispatch_fwd.cancel && !dispatch_fwd.permit);
		@(negedge clk);
		timebase_fwd='0;
	endtask
	task automatic begin_write(input int address, input int value);
		guest_fwd={2'd2,address,4'hf,value};
		slot(0);
	endtask
	task automatic write_reg(input int address, input int value);
		begin_write(address,value);
		slot(1);
		guest_fwd='0;
	endtask
	task automatic status(input int address, input int value);
		guest_fwd={2'd1,address,4'hf,32'b0};
		slot(0);
		slot(1);
		assert(guest_rev.rdata==value);
		guest_fwd='0;
	endtask

	task automatic startup_test;
		// Hold a write during startup. Any one missing completion must
		// prevent service, then the registered ready edge starts issue.
		for (int k=0;k<6;k++) begin
			done=6'h3f ^ (6'b1 << k);
			guest_fwd={2'd2,32'hf00500ec,4'hf,32'h123456};
			timebase_fwd=2'b10;
			reset=0;
			repeat (4) begin
				@(negedge clk);
				assert(guest_rev.selected && !timebase_rev.gfx_ready && !guest_rev.ready);
				assert(!palette_bus_fwd.request && !palette_bus_fwd.commit_io);
			end
			done='1;
			#1;
			assert(!timebase_rev.gfx_ready && !palette_bus_fwd.request);
			@(negedge clk);
			assert(timebase_rev.gfx_ready && palette_bus_fwd.request && !guest_rev.ready);
			assert(host_fwd.word_index==59);
			@(negedge clk);
			assert(!guest_rev.ready);
			@(negedge clk);
			assert(guest_rev.ready && palette_bus_fwd.commit_io);
			// Reset before the accepting edge. No old completion can
			// survive a restart, even with guest_due held high.
			reset=1;
			#1;
			assert(!timebase_rev.gfx_ready && !guest_rev.ready && !palette_bus_fwd.commit_io);
			@(negedge clk);
			guest_fwd='0;
			timebase_fwd='0;
			@(negedge clk);
		end
		reset=0;
		repeat (2) @(negedge clk);
		assert(timebase_rev.gfx_ready && !guest_rev.ready && !dispatch_fwd.cancel);
		$display("PASS six startup interlocks, registered RUNNING and reset before palette commit");
	endtask

	task automatic palette_test;
		edit_stall=1;
		upload_rev.space=0;
		upload_rev.fault=1;
		for (int k=0;k<3;k++) begin
			pal_busy=k==0;
			guest_fwd={2'd2,32'hf00500ec,k==1 ? 4'h5 : 4'hf,32'h123456};
			slot(0);
			slot(0);
			slot(1,0,k==0 ? 4 : k==1 ? 2 : 0);
			assert(pal_commits==(k==2 ? 1 : 0));
		end
		guest_fwd='0;
		edit_stall=0;
		upload_rev.space=1;
		upload_rev.fault=0;
		// The drain fault lost the device once. Acknowledge it, keeping STOP.
		assert(engine_resets>=1 && scan_resets==0 && alerts==1);
		status('hf005c308,'hc00);
		write_reg('hf005c304,5);
		status('hf005c308,'h400);
		status('hf005c304,1);
		$display("PASS palette busy, bad lanes and commit with upload and edit blocked");
	endtask

	task automatic release_test;
		write_reg('hf005c344,8);
		write_reg('hf005c348,1);
		upload_rev.space=0;
		begin_write('hf0270000,'hfeed1234);
		slot(0,1);
		assert(blanks==1 && pushes==0);
		upload_rev.space=1;
		slot(1);
		assert(pushes==1);
		guest_fwd='0;
		upload_rev='0;
		write_reg('hf005c30c,1);
		assert(dispatch_fwd.commit);
		picture_fwd.busy=1;
		begin_write('hf005c0b0,1);
		slot(1,1);
		assert(dispatch_fwd.cancel && !dispatch_fwd.permit && disables==1 && blanks==1);
		guest_fwd='0;
		picture_fwd.busy=0;
		slot(0,1);
		assert(cancels==1 && commits==1 && blanks==2);
		status('hf005c34c,2);
		status('hf005c350,4);
		upload_rev.empty=1;
		slot(0);
		status('hf005c34c,0);
		assert(cancels==1 && pushes==1);
		$display("PASS stalled FIFO, independent blank, one registered release and physical drain");
	endtask

	// Software owns page locks (ADR 0070). An unfinished upload neither
	// refuses OPEN nor defers dispatch, and DEFERRED reads zero.
	task automatic no_lock_test;
		upload_rev.space=1;
		write_reg('hf005c344,4);
		write_reg('hf005c348,1);
		write_reg('hf0270000,'hfeed1234);
		upload_rev.empty=0;
		write_reg('hf005c304,2);
		write_reg('hf005c30c,1);
		slot(0);
		assert(starts==1 && dispatch_fwd.permit && !dispatch_fwd.retire_ready);
		status('hf005c308,'h400);
		status('hf005c34c,2);
		upload_rev.empty=1;
		dispatch_rev.running=1;
		slot(0);
		assert(!dispatch_fwd.retire_ready);
		dispatch_rev.complete=1;
		validation_fwd={2'd0,32'h80000007};
		slot(0);
		assert(dispatch_fwd.cancel && dispatch_fwd.retire_ready);
		dispatch_rev='0;
		validation_fwd='0;
		slot(0);
		assert(cancels==2 && disables==1 && starts==1);
		$display("PASS dispatch beside an unfinished upload, CP retirement and isolated error");
	endtask

	// A scanout fault resets the engines and the display pipeline once. COMMIT
	// and OPEN are refused until GFX_CONTROL bit 2 is written.
	task automatic lost_test;
		int resets=engine_resets;
		picture_fwd.fault=1;
		slot(0);
		picture_fwd.fault=0;
		@(negedge clk);
		assert(engine_resets==resets+1 && scan_resets==1 && alerts==2);
		status('hf005c308,'he00);
		begin_write('hf005c30c,1);
		slot(1,0,4);
		guest_fwd='0;
		write_reg('hf005c348,1);
		status('hf005c34c,'h10);
		write_reg('hf005c304,'h4);
		status('hf005c308,'h600);
		write_reg('hf005c304,'h4);
		begin_write('hf005c304,8);
		slot(1,0,3);
		guest_fwd='0;
		write_reg('hf005c348,1);
		status('hf005c34c,'h1);
		write_reg('hf005c348,2);
		write_reg('hf005c30c,1);
		slot(0);
		assert(starts==2 && dispatch_fwd.permit && engine_resets==resets+1 && alerts==2);
		write_reg('hf005c0b0,1);
		$display("PASS scanout fault loses the device once, refuses COMMIT and OPEN, then dispatches after acknowledge");
	endtask

	task automatic protection_test;
		// Flip to an upper 32-bit half of a DDR beat on a same-blank completion.
		write_reg('hf005c304,2);
		write_reg('hf005c30c,1);
		slot(0);
		assert(dispatch_fwd.permit);
		// The CP reports slot 0 words 0, 1 and 5 after it starts the frame.
		@(negedge clk);
		validation_fwd={2'd1,32'd0};
		@(negedge clk);
		validation_fwd={2'd1,32'h100004};
		@(negedge clk);
		validation_fwd={2'd1,32'h11};
		@(negedge clk);
		validation_fwd='0;
		dispatch_rev.running=1;
		dispatch_rev.complete=1;
		repeat(3) @(negedge clk);
		timebase_fwd=2'b11;
		protection_fwd={1'b1,21'd0,2'b11};
		#1;
		assert(timebase_rev.irq10 && !protection_rev.allow);
		protection_fwd.halves=0;
		#1;
		assert(protection_rev.allow);
		protection_fwd={1'b1,21'h20000,2'b10};
		#1;
		assert(!protection_rev.allow);
		@(negedge clk);
		timebase_fwd='0;
		dispatch_rev='0;
		#1;
		assert(view_fwd.valid && view_fwd.data=='h100004 && !protection_rev.allow);
		protection_fwd.halves=2'b01;
		#1;
		assert(protection_rev.allow);
		protection_fwd.halves=2'b11;
		#1;
		assert(!protection_rev.allow);
		protection_fwd.beat_index=0;
		#1;
		assert(protection_rev.allow);
		picture_fwd.busy=1;
		@(negedge clk);
		protection_fwd.beat_index='h37fff;
		#1;
		assert(!view_fwd.valid && !protection_rev.allow);
		protection_fwd.beat_index='h38000;
		#1;
		assert(!protection_rev.allow);
		protection_fwd.halves=2'b10;
		#1;
		assert(protection_rev.allow);
		picture_fwd.busy=0;
		protection_fwd.beat_index='h20000;
		#1;
		assert(protection_rev.allow);
		$display("PASS same-blank flip and registered VRAM write protection");
	endtask

	initial begin
		guest_fwd='0;
		timebase_fwd='0;
		picture_fwd='0;
		protection_fwd='0;
		dispatch_rev='0;
		validation_fwd='0;
		upload_rev={1'b1,1'b1,1'b0};
		repeat(3) @(negedge clk);
		startup_test();
		palette_test();
		release_test();
		no_lock_test();
		lost_test();
		begin_write('hf005e800,1);
		slot(1,0,6);
		guest_fwd='0;
		protection_test();
		$finish;
	end
endmodule
