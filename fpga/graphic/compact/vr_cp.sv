// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module vr_cp (
	`include "cp_ports.svh"
);
	wire cfg_valid, group_valid, row_valid, row_managed, blit_valid;
	wire [8:0] cfg_addr;
	wire [31:0] cfg_data, blit_data;
	wire [7:0] group_x;
	wire [11:0] group_y;
	wire [3:0] group_mask, last_pc;
	wire [13:0] group_word;
	wire [23:0] row_addr;
	logic was_row;
	// One issue word may wait at the adapter. The scoreboard starts at
	// enqueue. Only the addressed consumer can release the occupied slot.
	wire deliver = issue_fwd.valid && (issue_fwd.op == 3 ? copy_fwd.ready : shade_fwd.ready);
	wire space = !issue_fwd.valid || deliver;
	v2_review_pkg::issue_fwd_t next_issue;
	always_ff @(posedge clk) begin
		if (reset) begin
			issue_fwd <= '0;
			was_row <= 0;
		end else begin
			if (space) issue_fwd <= next_issue;
			if (deliver && (issue_fwd.op == 1 || issue_fwd.op == 2))
				was_row <= issue_fwd.op == 2;
		end
	end
	assign next_issue = cfg_valid ? {1'b1,2'd0,1'b0,cfg_addr,cfg_data} :
		group_valid ? {1'b1,2'd1,group_x,group_y,group_mask,group_word,last_pc} :
		row_valid ? {1'b1,2'd2,17'b0,row_managed,row_addr} :
		blit_valid ? {1'b1,2'd3,10'b0,blit_data} : 45'd0;
	cons32_cp cp (
		.clk,.reset,
		.host_req(editing_fwd.request && host_fwd.word_index < 5120),
		.host_commit(editing_fwd.commit_io),
		.host_index(host_fwd.word_index[12:0]),.host_be(host_fwd.be),
		.host_data(write_data_fwd.data),.host_ready(editing_rev_ready),
		.initialized(editing_rev_initialized),.copying(editing_rev_copying),.host_q(editing_rev_data),
		.job(dispatch_fwd.job),.commit(dispatch_fwd.commit),.cancel(dispatch_fwd.cancel),
		.permit(dispatch_fwd.permit),.replay(dispatch_fwd.replay),
		.front(dispatch_fwd.front),.retire_ready(dispatch_fwd.retire_ready),
		.issue_hold(dispatch_fwd.issue_hold),
		.running(dispatch_rev.running),.complete(dispatch_rev.complete),.failed(dispatch_rev.failed),
		.events(validation_fwd),
		.cfg_valid,.cfg_addr,.cfg_data,.cfg_ready(space),
		.group_valid,.group_x,.group_y,.group_mask,.group_word,.last_pc,
		.group_ready(space),.group_done(shade_fwd.done && !was_row),
		.group_error(shade_fwd.fault),
		.row_valid,.row_managed,.row_addr,.row_ready(space),
		.row_done(shade_fwd.done && was_row),.row_error(shade_fwd.fault),
		.row_data(shade_fwd.data),
		.blit_valid,.blit_data,.blit_ready(space),.blit_done(copy_fwd.done),
		.blit_error(copy_fwd.fault)
	);
endmodule
