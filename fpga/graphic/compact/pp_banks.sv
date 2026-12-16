// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// One 256 x 32 bank per read port. A group cannot reissue before W.
// The arithmetic path bypasses write collisions. Reset clears validity
// at the caller, leaving the two synchronous RAM copies untouched.
module pp_banks (
	input logic clk, write, read_en,
	input logic [7:0] address, read_a, read_b,
	input logic [31:0] data,
	output logic [31:0] qa, qb
);
	(* ramstyle = "M10K, no_rw_check" *) logic [31:0] port_a [0:255];
	(* ramstyle = "M10K, no_rw_check" *) logic [31:0] port_b [0:255];
	always_ff @(posedge clk) begin
		if (write) begin
			port_a[address] <= data;
			port_b[address] <= data;
		end
		if (read_en) begin
			qa <= port_a[read_a];
			qb <= port_b[read_b];
		end
	end
endmodule
