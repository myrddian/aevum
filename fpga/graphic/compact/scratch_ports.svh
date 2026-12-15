// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
	input wire clk,
	input wire reset,
	input v2_review_pkg::local_fwd_t local_fwd,
	output v2_review_pkg::local_rev_t local_rev,
	input v2_review_pkg::local_copy_fwd_t local_copy_fwd,
	output v2_review_pkg::local_copy_rev_t local_copy_rev,
	output v2_review_pkg::scrub_fwd_t scrub_fwd,
	input v2_review_pkg::demand_fwd_t demand_fwd,
	output v2_review_pkg::demand_rev_t demand_rev,
	input v2_review_pkg::read_data_fwd_t read_data_fwd,
	output v2_review_pkg::fill_fwd_t fill_fwd,
	input v2_review_pkg::fill_rev_t fill_rev,
	input v2_review_pkg::cache_fwd_t cache_fwd
