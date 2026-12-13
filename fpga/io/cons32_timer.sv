// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_timer (
	input logic clk, reset, advance, write_period, acknowledge,
	input logic [31:0] data,
	output logic [31:0] period, remaining,
	output logic pending,
	output wire expiry
);
	wire [31:0] loaded = write_period ? data : remaining;
	assign expiry = advance && loaded == 1;
	always_ff @(posedge clk) begin
		if (reset) begin
			period <= 0;
			remaining <= 0;
			pending <= 0;
		end else if (advance) begin
			if (write_period) period <= data;
			if (expiry) remaining <= write_period ? data : period;
			else if (loaded != 0) remaining <= loaded - 1'b1;
			else remaining <= 0;
			if (expiry || acknowledge || write_period) pending <= expiry;
		end
	end
endmodule
