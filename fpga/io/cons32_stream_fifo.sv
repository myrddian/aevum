// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_stream_fifo (
	input logic clk, reset, advance, owner_change, push, frame, playable, at_end,
	input logic [31:0] data,
	output logic [8:0] count,
	output logic [31:0] misses,
	output wire [31:0] ingress,
	output wire take, start_play, drain, done, missed
);
	(* ramstyle = "MLAB, no_rw_check" *) logic [31:0] words[256];
	logic [7:0] first, last;
	wire [8:0] available = count + {8'd0,push};
	assign start_play = frame && (playable || available >= 64 || at_end);
	assign take = start_play && available != 0;
	assign drain = frame && at_end;
	assign done = at_end && (available == 0 || (available == 1 && take));
	assign missed = start_play && !at_end && available == 0;
	assign ingress = take ? (count != 0 ? words[first] : data) : 0;
	always_ff @(posedge clk) begin
		if (reset || (advance && owner_change)) begin
			count <= 0;
			first <= 0;
			last <= 0;
			misses <= 0;
		end else if (advance) begin
			if (push) begin
				words[last] <= data;
				last <= last+1'b1;
			end
			if (take) first <= first+1'b1;
			if (push != take) count <= take ? count-1'b1 : count+1'b1;
			if (missed && misses != '1) misses <= misses+1'b1;
		end
	end
endmodule
