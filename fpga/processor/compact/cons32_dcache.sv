// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Direct mapped 2 KiB. Four independent word tags per aligned DMA line.
// A probe borrows the lookup port only while the CSC withholds CPU credit.
module cons32_dcache #(parameter integer RAM_BITS=24) (
	input wire clk, reset,
	input wire [31:0] lookup_addr,
	input wire fill, write_local, clean, invalidate, invalidate_line,
	input wire [31:0] write_addr, write_data,
	output wire hit, dirty, any_dirty,
	output wire [31:0] data,
	output wire [RAM_BITS-12:0] victim_tag,
	output wire [3:0] probe_mask,
	output wire [127:0] probe_data
);
	// Reference and clock contract in ../split/cache-ram.md.
	// Synchronous tag and data lookup. The four sets of flags share
	// one RAM word so a DMA probe sees all the lanes on the same edge.
	localparam integer WIDTH=32+RAM_BITS-11;
	wire [6:0] row=lookup_addr[10:4];
	wire [1:0] lane=lookup_addr[3:2];
	wire ram=(lookup_addr >> RAM_BITS)==0 && lookup_addr[1:0]==0;
	wire [WIDTH-1:0] words[4];
	wire [3:0] matches_pa;
	wire [7:0] metadata;
	logic [127:0] initialized;
	logic ready;
	always_ff @(negedge clk) ready<=initialized[row];
	wire [3:0] valid=ready ? metadata[3:0] : 4'b0;
	wire [3:0] modified=ready ? metadata[7:4] : 4'b0;
	wire [3:0] selected=4'b1<<lane;
	wire [3:0] remove=invalidate ? matches_pa & (invalidate_line ? 4'hf : selected) : 4'b0;
	wire [3:0] clear=clean ? selected : 4'b0;
	wire [3:0] replace_word=(fill || write_local) ? 4'b1<<write_addr[3:2] : 4'b0;
	wire [3:0] enable=replace_word & ~(remove | clear);
	wire [3:0] next_valid=(valid & ~remove) | enable;
	wire [3:0] next_dirty=(modified & ~(remove | clear | enable)) | (write_local ? enable : 4'b0);
	wire change=|enable || |remove || clean;
	cons32_cache_bank #(.WIDTH(8),.BITS(7)) flags (
		.clk,.write(change && !reset),.dest(row),.lookup(row),
		.data({next_dirty,next_valid}),.q(metadata));

	// A count of nonempty dirty rows replaces a 512-input reduction.
	logic [7:0] dirty_rows;
	always_ff @(posedge clk) begin
		if (reset) begin
			initialized<=0;
			dirty_rows<=0;
		end else if (change) begin
			initialized[row]<=1;
			if (!(|modified) && |next_dirty) dirty_rows<=dirty_rows+1'b1;
			else if (|modified && !(|next_dirty)) dirty_rows<=dirty_rows-1'b1;
		end
	end
	assign any_dirty=dirty_rows!=0;
	genvar i;
	generate for (i=0;i<4;i++) begin : bank
		cons32_cache_bank #(.WIDTH(WIDTH),.BITS(7)) storage (
			.clk,.write(enable[i] && !reset),.dest(row),.lookup(row),
			.data({write_addr[RAM_BITS-1:11],write_data}),.q(words[i]));
		assign matches_pa[i]=ram && valid[i] &&
			words[i][WIDTH-1:32]==lookup_addr[RAM_BITS-1:11];
		assign probe_data[32*i+:32]=words[i][31:0];
	end endgenerate
	assign probe_mask=matches_pa & modified;
	assign hit=matches_pa[lane];
	assign dirty=modified[lane];
	assign data=words[lane][31:0];
	assign victim_tag=words[lane][WIDTH-1:32];
endmodule
