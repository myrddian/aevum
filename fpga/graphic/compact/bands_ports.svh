// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

	input logic clk,
	input logic reset,
	input logic read,
	input logic [13:0] raddr,
	input logic [13:0] waddr,
	input logic [31:0] data,
	input logic [3:0] enable,
	output logic valid,
	output logic [31:0] value,
	output logic initialized
