// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

	input logic clk,
	input logic reset,
	input logic rd_valid,
	input logic [3:0] rd_mask,
	input logic [51:0] rd_addr,
	input logic [10:0] wr_row,
	input logic [3:0] wr_mask,
	input logic [63:0] wr_data,
	output logic rd_ready,
	output logic rd_done,
	output logic [63:0] rd_data,
	output logic initialized
