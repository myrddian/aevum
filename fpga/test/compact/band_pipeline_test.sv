// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// The real integrated cadence is checked in packed_write_test. Here each
// slave can independently stall, delay a response or fail a transaction.
module band_pipeline_test;
	import v2_review_pkg::*;
	bit clk, reset=1;
	always #5 clk=!clk;
	issue_fwd_t issue_fwd;
	copy_fwd_t copy_fwd;
	local_copy_fwd_t local_copy_fwd, held_read;
	local_copy_rev_t local_copy_rev;
	transfer_fwd_t transfer_fwd, held_beat;
	transfer_rev_t transfer_rev;
	read_data_fwd_t read_data_fwd;
	vr_blitter blitter (.*);

	int ticks, reads, writes, delay_read, delay_write, replies, failures;
	int fail_read, fail_write;
	bit hold_scratch, hold_vram, vary, saw_error;
	wire read_done = delay_read==1;
	wire write_done = delay_write==1;
	wire bad_read = read_done && reads==fail_read;
	wire bad_write = write_done && writes==fail_write;
	wire ready = !hold_scratch && !bad_read && delay_read<=1 && (!vary || ticks%7!=0);
	wire grant_write = !hold_vram && !delay_write && (!vary || ticks%11>3);
	wire read_taken = local_copy_fwd.valid && ready;
	wire write_taken = transfer_fwd.valid && grant_write;
	assign local_copy_rev = {ready,read_done,bad_read,32'(reads)};
	assign transfer_rev = {write_taken,1'b0,write_done,bad_write};
	assign read_data_fwd = '0;

	task automatic check_stalls;
		if (held_read.valid) assert(local_copy_fwd==held_read);
		if (held_beat.valid) assert(transfer_fwd==held_beat);
		if (saw_error) begin
			assert(!local_copy_fwd.valid || held_read.valid);
			assert(!transfer_fwd.valid || held_beat.valid);
		end
		held_read = local_copy_fwd;
		held_read.valid = local_copy_fwd.valid && !ready;
		held_beat = transfer_fwd;
		held_beat.valid = transfer_fwd.valid && !grant_write;
	endtask
	task automatic check_acceptance;
		if (delay_read) delay_read <= delay_read-1;
		if (delay_write) delay_write <= delay_write-1;
		if (read_taken) begin
			assert(local_copy_fwd.space==2 && local_copy_fwd.be==0);
			assert(local_copy_fwd.word_index==reads && reads<160);
			reads <= reads+1;
			delay_read <= vary ? 1+ticks%5 : 1;
		end
		if (write_taken) begin
			assert(transfer_fwd.be==8'hff && transfer_fwd.beat_index==writes);
			assert(transfer_fwd.data=={32'(2*writes+2),32'(2*writes+1)});
			assert(writes<80);
			writes <= writes+1;
			delay_write <= vary ? 1+ticks%9 : 1;
		end
		assert(reads>=2*writes && reads<=2*writes+4);
	endtask
	always @(posedge clk) begin
		ticks <= ticks+1;
		if (reset) begin
			assert(!local_copy_fwd.valid && !transfer_fwd.valid && !copy_fwd.done);
			reads <= 0;
			writes <= 0;
			delay_read <= 0;
			delay_write <= 0;
			replies <= 0;
			failures <= 0;
			held_read = '0;
			held_beat = '0;
			saw_error = 0;
		end else begin
			check_stalls();
			check_acceptance();
			if (bad_read || bad_write) saw_error=1;
			if (copy_fwd.done) begin
				assert(!delay_read && !delay_write && !replies);
				assert(!local_copy_fwd.valid && !transfer_fwd.valid);
				assert(copy_fwd.fault==saw_error);
				replies <= replies+1;
				if (copy_fwd.fault) failures <= failures+1;
			end
		end
	end
	task automatic issue(input int payload);
		issue_fwd={1'b1,2'd3,10'd0,payload};
		@(posedge clk);
		assert(copy_fwd.ready);
		@(negedge clk);
		issue_fwd='0;
	endtask
	task automatic start(input int r, w, input bit stalls=0);
		reset=1;
		repeat(2) @(negedge clk);
		reset=0;
		fail_read=r;
		fail_write=w;
		vary=stalls;
		hold_scratch=0;
		hold_vram=0;
		issue(1 | (3<<3));
		issue(0);
		issue(0);
		issue(0);
		issue(0);
		issue(639);
	endtask
	task automatic check_failure;
		wait(replies);
		repeat(6) @(negedge clk);
		assert(failures==1 && replies==1 && !copy_fwd.ready);
	endtask
	task automatic fail_while_offered;
		// A local read fails while the first good beat waits for a grant.
		start(3,0);
		hold_vram=1;
		wait(saw_error);
		repeat(4) @(negedge clk);
		assert(transfer_fwd.valid && !replies);
		hold_vram=0;
		check_failure();
		assert(writes==1);

		// DDR fails while the next scratch word is held on its bus.
		start(0,1);
		wait(reads==3);
		@(negedge clk);
		hold_scratch=1;
		wait(saw_error);
		repeat(4) @(negedge clk);
		assert(local_copy_fwd.valid && !replies);
		hold_scratch=0;
		check_failure();
		assert(reads==4 && writes==1);
	endtask
	initial begin
		issue_fwd='0;
		start(0,0);
		hold_vram=1;
		wait(reads==4);
		repeat(20) @(negedge clk);
		assert(reads==4 && !writes && !replies);
		// Reset a full queue. The next command starts at word zero.
		start(0,0,1);
		wait(replies);
		assert(reads==160 && writes==80 && !failures);
		fail_while_offered();
		start(0,80,1);
		check_failure();
		assert(reads==160 && writes==80);
		start(160,0,1);
		check_failure();
		assert(reads==160 && writes<=79);
		$display("PASS packed FIFO stalls, reset, delayed and failing scratch and VRAM replies");
		$finish;
	end
	initial #100000 $fatal(1,"band pipeline timeout");
endmodule
