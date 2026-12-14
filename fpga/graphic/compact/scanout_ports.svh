// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
	input wire clk,
	input wire reset,
	input v2_review_pkg::view_fwd_t view_fwd,
	input v2_review_pkg::scan_begin_fwd_t scan_begin_fwd,
	output v2_review_pkg::scan_fwd_t scan_fwd,
	input v2_review_pkg::indexed_fwd_t indexed_fwd,
	output v2_review_pkg::indexed_rev_t indexed_rev,
	input v2_review_pkg::rgb_fwd_t rgb_fwd,
	output v2_review_pkg::rgb_rev_t rgb_rev,
	input v2_review_pkg::read_data_fwd_t read_data_fwd,
	output v2_review_pkg::video_fwd_t video_fwd,
	input v2_review_pkg::video_rev_t video_rev,
	output v2_review_pkg::scaler_fwd_t scaler_fwd,
	input v2_review_pkg::scaler_rev_t scaler_rev
