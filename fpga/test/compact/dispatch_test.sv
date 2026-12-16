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
	vr_control control (
		.download_fwd(),.download_rev('0),.download_busy(),
		.*, .editing_rev_initialized(1'b1), .editing_rev_ready(1'b1), .editing_rev_data('0),
		.copper_bus_rev_initialized(1'b1), .copper_bus_rev_locked(1'b0), .copper_bus_rev_data('0),
		.compose_bus_rev_initialized(1'b1), .compose_bus_rev_data('0), .palette_bus_rev('1),
		.scrub_fwd('1), .startup_fwd('1)
	);

	int pushes, disables, cancels, commits, blanks, starts;
	always @(posedge clk) if (!reset) begin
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

	task automatic conflict_test;
		upload_rev.space=1;
		write_reg('hf005c344,4);
		write_reg('hf005c348,1);
		write_reg('hf0270000,'hfeed1234);
		upload_rev.empty=0;
		write_reg('hf005c304,2);
		write_reg('hf005c30c,1);
		// CP reports use of the first VRAM page, then success.
		validation_fwd={2'd2,32'd0};
		@(negedge clk);
		validation_fwd={2'd3,32'd0};
		@(negedge clk);
		validation_fwd='0;
		slot(0);
		assert(starts==0 && !dispatch_fwd.permit);
		upload_rev.empty=1;
		slot(0);
		assert(starts==1 && dispatch_fwd.permit && !dispatch_fwd.retire_ready);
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
		$display("PASS upload lock through visibility, CP retirement and isolated error");
	endtask

	task automatic protection_test;
		// Flip to an upper 32-bit half of a DDR beat on a same-blank completion.
		write_reg('hf005c304,2);
		write_reg('hf005c30c,1);
		validation_fwd={2'd1,32'd0};
		@(negedge clk);
		validation_fwd={2'd1,32'h100004};
		@(negedge clk);
		validation_fwd={2'd1,32'h11};
		@(negedge clk);
		validation_fwd={2'd3,32'd0};
		@(negedge clk);
		validation_fwd='0;
		slot(0);
		assert(dispatch_fwd.permit);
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
		reset=0;
		release_test();
		conflict_test();
		begin_write('hf005e800,1);
		slot(1,0,6);
		guest_fwd='0;
		protection_test();
		$finish;
	end
endmodule
