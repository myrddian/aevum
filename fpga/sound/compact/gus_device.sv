// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Decoded 32-bit MMIO and private XS-DS interface. No CPU state crosses into the scanner.
module gus_device (
	input logic [40:0] synth_sample,
	output wire [2:0] oscillator,
	input logic clk, clk_mem, reset, guest_edge, request, write,
	input logic [11:0] offset,
	input logic [31:0] data,
	output wire ready, error, irq, tick,
	output wire [31:0] rdata,
	output wire signed [15:0] left, right,
	output wire aux_valid, aux_write,
	output wire [18:0] aux_word,
	output wire [31:0] aux_data,
	input logic aux_accept, aux_reply, aux_other,
	input logic [31:0] aux_q
);
	wire valid, store, done;
	wire [15:0] word_addr;
	wire [31:0] wdata, q;
	gus12 engine (.*);
	gus_port adapter (.*);
endmodule
