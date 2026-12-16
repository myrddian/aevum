// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
	input wire clk,
	input wire reset,
	input wire load_valid,
	input wire [31:0] load_data,
	input v2_review_pkg::host_fwd_t host_fwd,
	input v2_review_pkg::write_data_fwd_t write_data_fwd,
	input v2_review_pkg::palette_bus_fwd_t palette_bus_fwd,
	output v2_review_pkg::palette_bus_rev_t palette_bus_rev,
	input v2_review_pkg::blank_fwd_t blank_fwd,
	input v2_review_pkg::apply_fwd_t apply_fwd,
	input v2_review_pkg::enabled_fwd_t enabled_fwd,
	input v2_review_pkg::state_word_fwd_t state_word_fwd,
	input v2_review_pkg::scan_begin_fwd_t scan_begin_fwd,
	input v2_review_pkg::colour_fwd_t colour_fwd,
	output v2_review_pkg::colour_rev_t colour_rev,
	output v2_review_pkg::rgb_fwd_t rgb_fwd,
	input v2_review_pkg::rgb_rev_t rgb_rev
