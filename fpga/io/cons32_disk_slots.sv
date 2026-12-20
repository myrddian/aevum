// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// The disk slots of peripherals v15, one per hps_io disk. hps_io reports a mount with one
// img_mounted bit, and its size and read-only flag are valid only with that bit, so each slot
// latches its own. A guest reset keeps the slots, as it keeps a medium.
module cons32_disk_slots #(parameter integer DISKS=10) (
	input logic clk,
	input logic [DISKS-1:0] mount,
	input logic readonly_image,
	input logic [63:0] image_bytes,
	input logic [3:0] slot,
	output wire loaded,
	output wire [31:0] blocks,
	output wire readonly
);
	logic [32*DISKS-1:0] sectors = 0;
	logic [DISKS-1:0] protect = 0;
	// Whole blocks, at most 2^32 - 1. An image under one block leaves the slot empty.
	wire [31:0] size = |image_bytes[63:41] ? '1 : image_bytes[40:9];
	assign loaded = size != 0;
	assign blocks = slot < DISKS ? sectors[32*slot +: 32] : 0;
	assign readonly = slot < DISKS && protect[slot];
	always_ff @(posedge clk)
		for (int i=0; i<DISKS; i++)
			if (mount[i]) begin
				sectors[32*i +: 32] <= size;
				protect[i] <= readonly_image && loaded;
			end
endmodule
