// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module vr_drain (
	`include "drain_ports.svh"
);
	(* ramstyle = "M10K, no_rw_check" *) logic [31:0] fifo[0:255];
	logic [7:0] rd, wr;
	logic [8:0] count;
	logic [21:0] position;
	logic [31:0] head;
	logic loaded, issued, failed;
	wire fault = failed || draining_rev_fault;
	wire pop = issued && draining_rev_visible && !fault;
	wire [8:0] remaining = count - {8'd0,pop};
	wire push = upload_fwd.push && upload_rev.space;
	wire [7:0] next_rd = rd + {7'd0,pop};
	assign upload_rev.space = !reset && !fault && remaining < 9'd256;
	assign upload_rev.empty = remaining == 0;
	assign upload_rev.fault = fault;
	assign draining_fwd.valid = loaded && !issued && !failed && !reset;
	assign draining_fwd.word_index = position;
	assign draining_fwd.data = head;
	always_ff @(posedge clk) begin
		head <= fifo[next_rd];
		if (push) fifo[wr] <= write_data_fwd.data;
		if (reset) begin
			rd <= 0;
			wr <= 0;
			count <= 0;
			loaded <= 0;
			issued <= 0;
			failed <= 0;
			position <= 0;
		end else begin
			if (draining_rev_fault) failed <= 1;
			if (draining_rev_take) issued <= 1;
			if (pop) issued <= 0;
			loaded <= |remaining;
			rd <= next_rd;
			count <= remaining + {8'd0,push};
			if (push) wr <= wr+1'b1;
			if (upload_fwd.open && upload_rev.empty)
				position <= write_data_fwd.data[23:2];
			else if (pop)
				position <= position+1'b1;
		end
	end
endmodule
