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
	always_ff @(posedge clk) begin
		if (reset) was_row <= 0;
		else if (shade_fwd.ready && (group_valid || row_valid)) was_row <= row_valid;
	end
	assign issue_fwd = cfg_valid ? {1'b1,2'd0,1'b0,cfg_addr,cfg_data} :
		group_valid ? {1'b1,2'd1,group_x,group_y,group_mask,group_word,last_pc} :
		row_valid ? {1'b1,2'd2,17'b0,row_managed,row_addr} :
		blit_valid ? {1'b1,2'd3,10'b0,blit_data} : 45'd0;
	/* verilator lint_off PINCONNECTEMPTY */
	cons32_cp cp (
		.clk,.reset,
		.host_req(editing_fwd.request && host_fwd.word_index < 5120),
		.host_commit(editing_fwd.commit_io),
		.host_index(host_fwd.word_index[12:0]),.host_be(host_fwd.be),
		.host_data(write_data_fwd.data),.host_ready(editing_rev_ready),
		.initialized(editing_rev_initialized),.host_q(editing_rev_data),
		.commit(dispatch_fwd.commit),.cancel(dispatch_fwd.cancel),
		.permit(dispatch_fwd.permit),.replay(dispatch_fwd.replay),
		.front(dispatch_fwd.front),.retire_ready(dispatch_fwd.retire_ready),
		.issue_hold(dispatch_fwd.issue_hold),
		.validating(dispatch_rev.validating),.pending(dispatch_rev.pending),
		.editable(dispatch_rev.editable),.started(dispatch_rev.started),
		.running(dispatch_rev.running),.complete(dispatch_rev.complete),.failed(dispatch_rev.failed),
		.verdict(),.code(),.index(),.events(validation_fwd),
		.cfg_valid,.cfg_addr,.cfg_data,.cfg_ready(shade_fwd.ready),
		.group_valid,.group_x,.group_y,.group_mask,.group_word,.last_pc,
		.group_ready(shade_fwd.ready),.group_done(shade_fwd.done && !was_row),
		.group_error(shade_fwd.fault),
		.row_valid,.row_managed,.row_addr,.row_ready(shade_fwd.ready),
		.row_done(shade_fwd.done && was_row),.row_error(shade_fwd.fault),
		.row_data(shade_fwd.data),
		.blit_valid,.blit_data,.blit_ready(copy_fwd.ready),.blit_done(copy_fwd.done),
		.blit_error(copy_fwd.fault)
	);
	/* verilator lint_on PINCONNECTEMPTY */
endmodule
