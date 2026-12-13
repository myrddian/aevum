// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Guest writes commit at 16 MHz. The faster read port settles before the guest samples its reply.
module cons32_io_ram #(parameter integer BITS=8, WORDS=256) (
	input logic clk, clk_mem,
	input logic [BITS-1:0] wr_addr, rd_addr,
	input logic [3:0] enables,
	input logic [31:0] data,
	output wire [31:0] q
);
`ifdef CONS32_QUARTUS
	altsyncram #(.operation_mode("DUAL_PORT"), .intended_device_family("Cyclone V"), .ram_block_type("M10K"),
		.width_a(32), .width_b(32), .widthad_a(BITS), .widthad_b(BITS), .numwords_a(WORDS), .numwords_b(WORDS),
		.width_byteena_a(4), .byte_size(8), .address_reg_b("CLOCK1"), .outdata_reg_b("UNREGISTERED"),
		.read_during_write_mode_mixed_ports("DONT_CARE")) storage (
		.clock0(clk), .clock1(clk_mem), .address_a(wr_addr), .address_b(rd_addr),
		.data_a(data), .byteena_a(enables), .wren_a(|enables), .q_b(q));
`else
	logic [31:0] words[WORDS];
	logic [BITS-1:0] read_index;
	always_ff @(posedge clk_mem) read_index <= rd_addr;
	always_ff @(posedge clk)
		for (int b=0; b<4; b++)
			if (enables[b]) words[wr_addr][b*8 +: 8] <= data[b*8 +: 8];
	assign q = words[read_index];
`endif
endmodule
