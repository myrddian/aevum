// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// See split/mmu.md for the cache bank edge contract.
module cons32_cache_bank #(parameter integer WIDTH=44, BITS=9) (
	input wire clk, write,
	input wire [BITS-1:0] dest, lookup,
	input wire [WIDTH-1:0] data,
	output wire [WIDTH-1:0] q
);
	`ifdef CONS32_QUARTUS
	altsyncram #(
		.operation_mode("DUAL_PORT"), .intended_device_family("Cyclone V"),
		.ram_block_type("M10K"), .width_a(WIDTH), .width_b(WIDTH),
		.widthad_a(BITS), .widthad_b(BITS), .numwords_a(1<<BITS), .numwords_b(1<<BITS),
		.address_reg_b("CLOCK1"), .outdata_reg_b("UNREGISTERED"),
		.read_during_write_mode_mixed_ports("DONT_CARE")
	) storage (
		.clock0(clk), .wren_a(write), .address_a(dest), .data_a(data),
		.clock1(~clk), .address_b(lookup), .q_b(q)
	);
	`else
	logic [WIDTH-1:0] words[0:(1<<BITS)-1];
	logic [WIDTH-1:0] sampled;
	always_ff @(posedge clk) if (write) words[dest]<=data;
	always_ff @(negedge clk) sampled<=words[lookup];
	assign q=sampled;
	`endif
endmodule
