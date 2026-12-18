// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module cons32_cp (
	`include "cp_inner.svh"
);
	logic active, have_active, queued;
	logic retiring;
	wire fatal;
	wire [12:0] va,ea;
	wire [31:0] vq,eq;
	wire copying, accepted_host;
	wire walk_done;
	wire [3:0] walk_code;
	wire [9:0] walk_pc;
	wire [33:0] walk_events;
	wire bad_run = retiring && events[31];
	wire finishing = complete && retire_ready;
	// A COMMIT queues the frozen bank at once. Words are checked as they run.
	wire launch = initialized && !fatal && permit && !bad_run && (!running || finishing) &&
		((queued && !cancel) || (replay && have_active && !queued));
	wire swap = launch && queued && !job;
	// A failing walk must capture its result before it can retire.
	// Keep the successful completion bypass for same-cycle presentation.
	assign complete = retiring || (walk_done && walk_code == 0);
	wire editable = initialized && !fatal && !queued;
	assign host_ready = accepted_host;
	// FAILED follows the retirement of the engine error, so the controller
	// records code 10 before it resets the engines and reports LOST.
	assign failed = fatal && !walk_done && !retiring;

	cp_store slots (
		.clk,.reset,.swap,.active,
		.host_req(host_req && (editable || host_be == 0)),.host_commit,
		.host_index,.host_be,.host_data,.host_ready(accepted_host),
		.initialized,.copying,.host_q,.va,.vq,.ea,.eq
	);
	// The single walker reads the frame descriptor and then the list.
	// A job reads the producer bank without swapping it.
	/* verilator lint_off PINCONNECTEMPTY */
	assign va = ea;
	// Register the entire shared event bus. In particular, cancel cannot
	// change the visible result this cycle. Kind 1 carries the frame pair.
	// Kind 0 + bit 31 carries the failed PC and code until retirement.
	always_ff @(posedge clk) begin
		if (reset)
			events <= 0;
		else if (running && !walk_done && !retiring)
			events <= cancel ? 34'd0 : walk_events;
		else if (walk_done && walk_code != 0)
			events <= {2'd0,1'b1,5'd0,walk_pc,12'd0,walk_code};
		else if (!retiring || retire_ready)
			events <= 0;
	end
	cp_walk executor (
		.clk,.reset,.job,.hold(issue_hold),
		.launch,.front,.events(walk_events),
		.address(ea),.q(job ? vq : eq),.done(walk_done),.failed(fatal),
		.reason(walk_code),.index(walk_pc),.cfg_valid,.cfg_addr,.cfg_data,.cfg_ready,
		.group_valid,.group_x,.group_y,.group_mask,.group_word,.last_pc,
		.group_ready,.group_done,.group_error,
		.row_valid,.row_addr,.row_managed,.row_ready,.row_done,.row_error,.row_data,
		.blit_valid,.blit_data,.blit_ready,.blit_done,.blit_error
	);
	/* verilator lint_on PINCONNECTEMPTY */

	always_ff @(posedge clk) begin
		if (reset) begin
			active <= 0;
			have_active <= 0;
			queued <= 0;
			retiring <= 0;
			running <= 0;
		end else begin
			if (commit && !fatal)
				queued <= 1;
			if (cancel)
				queued <= 0;
			if (walk_done || retiring) begin
				retiring <= !finishing;
				running <= !finishing;
				if (bad_run && finishing && !job) have_active <= 0;
			end
			if (launch) begin
				running <= 1;
				if (job) queued <= 0;
				if (swap) begin
					active <= !active;
					have_active <= 1;
					queued <= 0;
				end
			end
		end
	end
endmodule
