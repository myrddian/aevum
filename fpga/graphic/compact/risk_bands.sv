// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module risk_bands (
	`include "bands_ports.svh"
);
	logic [13:0] scrub;
	wire [13:0] target = initialized ? waddr : scrub;
	always_ff @(posedge clk) begin
		valid <= !reset && initialized && read;
		if (reset) begin
			scrub <= 0;
			initialized <= 0;
		end else if (!initialized) begin
			scrub <= scrub + 1'b1;
			initialized <= &scrub;
		end
	end
	genvar k;
	generate
	for (k = 0; k < 4; k++) begin : lanes
		(* ramstyle = "M10K" *) logic [7:0] bytes [0:16383];
		always_ff @(posedge clk) begin
			if (!reset && (!initialized || enable[k]))
				bytes[target] <= initialized ? data[k*8+:8] : 0;
			value[k*8+:8] <= bytes[raddr];
		end
	end
	endgenerate
endmodule
