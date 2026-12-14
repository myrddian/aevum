// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module cons32_cp (
	`include "cp_inner.svh"
);
	logic active, have_active, checking, queued, request_check;
	logic retiring, fatal;
	wire [12:0] va,ea;
	wire [31:0] vq,eq;
	wire copying, accepted_host;
	wire checked, ended, engine_fault;
	wire [3:0] result;
	wire [9:0] bad_pc;
	wire check_start = request_check && !copying && !cancel && !running;
	wire metadata = (check_start || checking);
	wire walk_done;
	wire [3:0] walk_code;
	wire [9:0] walk_pc;
	wire [33:0] walk_events;
	wire bad_run = retiring && events[31];
	wire success = checked && result == 0 && !cancel;
	wire switch_slot = (queued || success) && !cancel;
	wire finishing = complete && retire_ready;
	logic deferred;
	wire launch = initialized && !fatal && !engine_fault && permit && !bad_run && (!running || finishing) &&
		(switch_slot || (replay && have_active && !queued && !checked));
	wire swap = launch && switch_slot;
	wire execute = (launch || deferred) && !issue_hold;
	always_ff @(posedge clk) begin
		if (reset) deferred <= 0;
		else if (launch || deferred) deferred <= issue_hold;
	end
	// A failing walk must capture its result before it can retire.
	// Keep the successful completion bypass for same-cycle presentation.
	assign complete = retiring || (ended && walk_code == 0);
	assign editable = initialized && !fatal && !(checking || request_check || queued);
	assign validating = checking || request_check;
	assign pending = queued;
	assign host_ready = accepted_host;
	assign failed = engine_fault;

	cp_store slots (
		.clk,.reset,.swap,.active,
		.host_req(host_req && (editable || host_be == 0)),.host_commit,
		.host_index,.host_be,.host_data,.host_ready(accepted_host),
		.initialized,.copying,.host_q,.va,.vq,.ea,.eq
	);
	// The single walker reads the fixed slot header and 31 surface records
	// for upload locks. It first fetches a command only on execution.
	/* verilator lint_off PINCONNECTEMPTY */
	assign va = ea;
	assign checked = checking && walk_done;
	assign result = walk_code;
	assign bad_pc = walk_pc;
	assign ended = walk_done && !checking;
	// Register the entire shared event bus. In particular, cancel may reset
	// a descriptor walk, but it cannot change the visible result this cycle.
	// Kind 0 + bit 31 carries the failed PC and code until retirement.
	always_ff @(posedge clk) begin
		if (reset)
			events <= 0;
		else if (checking)
			events <= cancel ? 34'd0 : walk_events;
		else if (ended && walk_code != 0)
			events <= {2'd0,1'b1,5'd0,walk_pc,12'd0,walk_code};
		else if (!retiring || retire_ready)
			events <= 0;
	end
	cp_walk executor (
		.clk,.reset(reset || (cancel && checking)),.metadata,
		.launch(execute || (check_start)),.front,.events(walk_events),
		.address(ea),.q(metadata ? vq : eq),.done(walk_done),.failed(engine_fault),
		.reason(walk_code),.index(walk_pc),.cfg_valid,.cfg_addr,.cfg_data,.cfg_ready,
		.group_valid,.group_x,.group_y,.group_mask,.group_word,.last_pc,
		.group_ready,.group_done,.group_error,
		.row_valid,.row_addr,.row_managed,.row_ready,.row_done,.row_error,.row_data,
		.blit_valid,.blit_data,.blit_ready,.blit_done,.blit_error
	);
	/* verilator lint_on PINCONNECTEMPTY */

	always_ff @(posedge clk) begin
		verdict <= 0;
		started <= 0;
		if (reset) begin
			active <= 0;
			have_active <= 0;
			checking <= 0;
			request_check <= 0;
			queued <= 0;
			retiring <= 0;
			running <= 0;
			fatal <= 0;
			code <= 0;
			index <= 0;
		end else begin
			if (commit && editable && !host_req)
				request_check <= 1;
			if (check_start) begin
				request_check <= 0;
				checking <= 1;
			end
			if (checked && !cancel) begin
				checking <= 0;
				verdict <= 1;
				code <= result;
				index <= result == 0 ? 0 : bad_pc;
				queued <= result == 0;
			end
			if (cancel) begin
				request_check <= 0;
				checking <= 0;
				queued <= 0;
			end
			if (ended || retiring) begin
				retiring <= !finishing;
				running <= !finishing;
				if (bad_run && finishing) have_active <= 0;
			end
			if (launch) begin
				started <= 1;
				running <= 1;
				if (swap) begin
					active <= !active;
					have_active <= 1;
					queued <= 0;
				end
			end
			if (engine_fault) begin
				fatal <= 1;
				running <= 0;
			end
		end
	end
endmodule
