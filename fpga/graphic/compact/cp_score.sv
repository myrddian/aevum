// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module cp_score (
	input logic clk, reset, clear,
	input logic group_take, group_done, group_error,
	input logic row_take, row_done, row_error,
	input logic blit_take, blit_done, blit_error,
	input logic band, managed, row_managed,
	input logic [2:0] src, dst,
	input logic source_used,
	output logic group_ok, row_ok, blit_ok, quiet, pp_free, broken
);
	// Include the issue register and replies in the group limit. The walker drains
	// before changing draw, so all live groups have identical hazards.
	logic [3:0] groups;
	wire shading = |groups;
	logic fetching, storing, latched;
	logic [4:0] live_read, live_write, live_src, live_dst;
	wire [4:0] next_src = source_used ? 5'b1 << src : 0;
	wire [4:0] next_dst = 5'b1 << dst;
	wire [4:0] output_space = band ? 5'b10000 : 5'b01000;
	wire [4:0] samples = output_space | {2'b0,2'b11,managed};
	wire [4:0] row_space = row_managed ? 5'b1 : 5'b10;
	wire failure = (shading && group_done && group_error) ||
		(fetching && row_done && row_error) || (storing && blit_done && blit_error);
	assign broken = latched || failure;
	assign pp_free = !shading && !fetching;
	assign quiet = pp_free && !storing;
	`ifdef PP_EIGHT
	localparam int LIMIT = 8;
	`else
	localparam int LIMIT = 12;
	`endif
	// A registered successful DONE frees its credit on this edge.
	// The failure term in broken blocks a simultaneous fault and issue.
	assign group_ok = (groups != LIMIT || group_done) && !fetching && !broken && (!storing ||
		!(|(samples & live_dst) || |(output_space & (live_src | live_dst))));
	assign row_ok = pp_free && !broken && (!storing || !(|(row_space & live_dst)));
	assign blit_ok = !storing && !broken && (pp_free ||
		!(|(next_src & live_write) || |(next_dst & (live_write | live_read))));

	always_ff @(posedge clk) begin
		if (reset || clear) begin
			groups <= 0;
			fetching <= 0;
			storing <= 0;
			latched <= 0;
		end else begin
			if (failure)
				latched <= 1;
			if (group_take || row_take) begin
				// Disjointness applies only to the previous store.
				// Keep subsequent VRAM writers behind live groups.
				live_read <= (row_take ? row_space : samples) | 5'b1;
				live_write <= row_take ? 0 : output_space;
			end
			if (group_done && group_error)
				groups <= 0;
			else if (group_take && !group_done)
				groups <= groups + 1'b1;
			else if (group_done && !group_take && shading)
				groups <= groups - 1'b1;
			if (row_take || row_done)
				fetching <= row_take;
			if (blit_take) begin
				live_src <= next_src;
				live_dst <= next_dst;
			end
			if (blit_take || blit_done)
				storing <= blit_take;
		end
	end
endmodule
