// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// The legacy console endpoint stores 80 x 30 character/attribute pairs for CPU and list copies.
module cons32_text_rows (
	input logic clk, clk_mem, reset, wr,
	input logic [10:0] index,
	input logic [3:0] lanes,
	input logic [31:0] data,
	output wire [31:0] q
);
	logic [37:0] used_groups;
	(* ramstyle = "MLAB, no_rw_check" *) logic [31:0] marks[38];
	wire [5:0] group_id = index[10:5];
	wire [31:0] mask = used_groups[group_id] ? marks[group_id] : 0;
	wire initialized = mask[index[4:0]];
	always_ff @(posedge clk) begin
		if (reset) used_groups <= 0;
		else if (wr) begin
			used_groups[group_id] <= 1;
			marks[group_id] <= mask | (32'd1 << index[4:0]);
		end
	end
	wire [31:0] fetched, write_data;
	wire [3:0] enables = wr ? (initialized ? lanes : 4'hf) : 0;
	cons32_io_ram #(.BITS(11), .WORDS(1200)) storage (.clk, .clk_mem, .wr_addr(index), .rd_addr(index),
		.enables, .data(write_data), .q(fetched));
	genvar b;
	generate for (b=0; b<4; b=b+1) begin : bytes
		localparam [7:0] EMPTY = (b%2) ? 8'h07 : 8'h20;
		assign write_data[b*8 +: 8] = lanes[b] ? data[b*8 +: 8] : EMPTY;
		assign q[b*8 +: 8] = lanes[b] ? (initialized ? fetched[b*8 +: 8] : EMPTY) : 8'd0;
	end endgenerate
endmodule
