// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

	input logic clk,
	input logic reset,
	input logic read,
	input logic [23:0] address,
	input logic half,
	input logic invalidate,
	input logic taken,
	input logic give,
	input logic [63:0] data,
	input logic fault,
	output logic ready,
	output logic done,
	output logic failed,
	output logic [15:0] value,
	output logic request,
	output logic [20:0] base
