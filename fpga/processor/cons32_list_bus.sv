// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// One physical bus. The CPU bus unit retains a logical request across a borrowed LOCK_WAIT.
module cons32_list_bus #(parameter bit HOLD_WRITE_DATA = 1, parameter integer AGE_BITS = 32) (
	input logic clk, reset, advance, terminal_edge,
	input logic [1:0] cpu_command,
	input logic [31:0] cpu_address, cpu_data,
	input logic [AGE_BITS-1:0] cpu_waited,
	input logic [3:0] cpu_lanes,
	input logic cpu_busy_next, ready, lock_wait,
	// Post-tick invalidation of the surviving or newly granted request, before its next presentation.
	input logic discard_after_tick,
	// Priority candidates follow completion, before CPU execution. Normal candidates follow list_step.
	// The engine excludes expired timed requests and supplies only eligible PCM words.
	input logic [3:0] timed, critical, urgent, normal,
	output wire deny_own, deny_prefetch,
	output wire grant,
	output wire [1:0] selected,
	input logic list_write,
	input logic [31:0] list_address, list_data,
	output logic list_owner,
	output logic [1:0] owner_channel,
	output wire cpu_ready, list_complete,
	output wire [1:0] command,
	output wire [31:0] address, wdata,
	output wire [AGE_BITS-1:0] waited,
	output wire [3:0] lanes
);
	logic [1:0] visit;
	logic [2:0] grants;
	logic saved_write;
	logic [31:0] saved_address;
	logic [AGE_BITS-1:0] list_waited;
	// The full trace counts every wait. A narrow endpoint age saturates on a stretched transfer.
	wire [AGE_BITS-1:0] next_age = AGE_BITS != 32 && (&list_waited) ? list_waited : list_waited + 1'b1;

	wire [3:0] preferred = |timed ? timed : |critical ? critical : urgent;
	wire guaranteed = |(timed | critical);
	wire busy = list_owner && !ready;
	wire presented = list_owner || cpu_command != 0;
	wire issue_edge = advance && !terminal_edge && !busy && !reset;
	wire borrow = !list_owner && cpu_command != 0 && lock_wait && guaranteed;
	wire normal_visit = issue_edge && !cpu_busy_next && !presented && preferred == 0;
	assign deny_own = busy || guaranteed;
	assign deny_prefetch = busy || preferred != 0;
	assign grant = issue_edge && ((preferred != 0 && (!cpu_busy_next || borrow)) ||
	                             (normal_visit && normal != 0));

	function automatic [1:0] first(input logic [3:0] mask);
		if (mask[0]) return 0;
		if (mask[1]) return 1;
		if (mask[2]) return 2;
		return 3;
	endfunction

	wire [7:0] doubled = {normal, normal};
	wire [3:0] rotated = 4'(doubled >> visit);
	assign selected = preferred != 0 ? first(preferred) : visit + first(rotated);

	always_ff @(posedge clk) begin
		if (reset) begin
			visit <= 0;
			grants <= 0;
		end else if (normal_visit) begin
			if (normal == 0) grants <= 0;
			else if (selected != visit) begin
				visit <= selected;
				grants <= 1;
			end else if (grants == 7) begin
				visit <= visit + 2'd1;
				grants <= 0;
			end else grants <= grants + 3'd1;
		end
	end

	always_ff @(posedge clk) begin
		if (reset) list_owner <= 0;
		else if (advance) list_owner <= (busy || grant) && !discard_after_tick;
		if (reset) list_waited <= 0;
		else if (advance) list_waited <= busy && !discard_after_tick ? next_age : '0;
		if (grant) begin
			owner_channel <= selected;
			saved_write <= list_write;
			saved_address <= list_address;
		end
	end

	assign cpu_ready = advance && !reset && !list_owner && ready;
	assign list_complete = advance && !reset && list_owner && ready;
	assign command = list_owner ? (saved_write ? 2'd2 : 2'd1) : cpu_command;
	assign address = list_owner ? saved_address : cpu_address;
	// A single executor can hold the write operand itself until completion.
	wire [31:0] write_data;
	generate
	if (HOLD_WRITE_DATA) begin : latch_data
		logic [31:0] saved_data;
		always_ff @(posedge clk) if (grant) saved_data <= list_data;
		assign write_data = saved_data;
	end else begin : held_operand
		assign write_data = saved_write ? list_data : 32'd0;
	end
	endgenerate
	assign wdata = list_owner ? write_data : cpu_data;
	assign waited = list_owner ? list_waited : cpu_waited;
	assign lanes = list_owner ? 4'hf : cpu_lanes;
endmodule
