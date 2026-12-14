// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module vr_refill (
	`include "refill_ports.svh"
);
	wire [20:0] aligned;
	logic [3:0] beat;
	always_ff @(posedge clk) begin
		if (reset || fill_rev.take) beat <= 0;
		else if (fill_rev.give) beat <= beat + 1'b1;
	end
	wire bad_end = fill_rev.last != (fill_rev.give && &beat);
	wire request;
	risk_refill cache (
		.clk,.reset,.read(demand_fwd.valid),.address(demand_fwd.address),
		.half(demand_fwd.half),.invalidate(cache_fwd.invalidate),
		.taken(fill_rev.take),.give(fill_rev.give),.data(read_data_fwd.data),
		.fault(fill_rev.fault || bad_end),.ready(demand_rev.ready),.done(demand_rev.done),
		.failed(demand_rev.fault),.value(demand_rev.data),.request,.base(aligned)
	);
	assign fill_fwd = {request && !reset,aligned[20:4]};
endmodule
