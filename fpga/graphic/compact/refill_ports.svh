// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
	input wire clk,
	input wire reset,
	input v2_review_pkg::demand_fwd_t demand_fwd,
	output v2_review_pkg::demand_rev_t demand_rev,
	input v2_review_pkg::read_data_fwd_t read_data_fwd,
	output v2_review_pkg::fill_fwd_t fill_fwd,
	input v2_review_pkg::fill_rev_t fill_rev,
	input v2_review_pkg::cache_fwd_t cache_fwd,
	input wire rd_valid,
	input wire [3:0] rd_mask,
	input wire [63:0] rd_addr,
	output wire rd_ready, rd_done,
	output wire [31:0] rd_data,
	input wire [12:0] wr_row,
	input wire [7:0] wr_mask,
	input wire [63:0] wr_data,
	output wire initialized
