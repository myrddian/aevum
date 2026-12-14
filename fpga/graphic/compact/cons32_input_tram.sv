// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Four independent byte addresses. One accepted vector returns in 1..4 clocks.
module cons32_input_tram (
	input logic clk, reset,
	input logic rd_valid,
	input logic [3:0] rd_mask,
	input logic [63:0] rd_addr,
	output logic rd_ready, rd_done,
	output logic [31:0] rd_data,
	input logic [12:0] wr_row,
	input logic [7:0] wr_mask,
	input logic [63:0] wr_data,
	output logic initialized
);
	logic [12:0] clear_row;
	wire [12:0] write_row = initialized ? wr_row : clear_row;
	logic [63:0] held;
	logic [3:0] pending, launched, answer_mask;
	wire busy = |pending;
	wire accept = rd_ready && rd_valid;
	wire [63:0] addresses = busy ? held : rd_addr;
	wire [3:0] live = busy ? pending : rd_mask & {4{accept}};
	wire [2:0] slice [0:3];
	wire [12:0] row [0:3];
	wire [12:0] selected [0:7];
	wire [7:0] result [0:7];
	wire [3:0] issued;
	wire [3:0] left = live & ~issued;
	assign rd_ready = initialized && !busy && !reset;

	always_ff @(posedge clk) begin
		if (reset) begin
			clear_row <= 0;
			initialized <= 0;
		end else if (!initialized) begin
			clear_row <= clear_row + 1'b1;
			if (&clear_row)
				initialized <= 1;
		end
	end

	always_ff @(posedge clk) begin
		if (reset) begin
			pending <= 0;
			launched <= 0;
			rd_done <= 0;
		end else begin
			if (accept) begin
				held <= rd_addr;
				answer_mask <= rd_mask;
			end
			launched <= issued;
			pending <= left;
			rd_done <= (accept || busy) && !(|left);
		end
	end

	genvar s, k;
	generate
	for (s = 0; s < 8; s = s + 1) begin : storage
		// A beat has one byte per slice. The XOR is its own inverse.
		wire [2:0] lane = s[2:0] ^ write_row[5:3];
		wire enable = !initialized || wr_mask[lane];
		wire [7:0] data = initialized ? wr_data[lane*8+:8] : 8'd0;
		wire [12:0] addr = live[0] && slice[0] == s[2:0] ? row[0] :
			live[1] && slice[1] == s[2:0] ? row[1] :
			live[2] && slice[2] == s[2:0] ? row[2] : row[3];
		assign selected[s] = addr;
		(* ramstyle = "M10K, no_rw_check" *) logic [7:0] bytes [0:8191];
		logic [7:0] q, forwarded;
		logic same;
		always_ff @(posedge clk) begin
			if (enable && !reset)
				bytes[write_row] <= data;
			q <= bytes[addr];
			same <= enable && write_row == addr;
			forwarded <= data;
		end
		assign result[s] = same ? forwarded : q;
	end

	for (k = 0; k < 4; k = k + 1) begin : reader
		wire [15:0] a = addresses[k*16+:16];
		assign slice[k] = a[2:0] ^ a[8:6];
		assign row[k] = a[15:3];
		assign issued[k] = live[k] && selected[slice[k]] == row[k];
		logic [2:0] bank;
		logic [7:0] saved;
		wire [7:0] newest = result[bank];
		always_ff @(posedge clk) begin
			bank <= slice[k];
			if (launched[k])
				saved <= newest;
		end
		assign rd_data[k*8+:8] = answer_mask[k] ? (launched[k] ? newest : saved) : 8'd0;
	end
	endgenerate
endmodule
