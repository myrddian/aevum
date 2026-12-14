// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// 11 independent sources. A pulse wins over a simultaneous ACK, including
// while a graphics transfer is holding the processor.
module cons32_irq (
	input logic clk, reset, request, write,
	input logic [1:0] regno,
	input logic [10:0] data, events,
	output wire [10:0] readback,
	output wire refused, irq
);
	logic [10:0] pending, enables;
	wire ack = request && write && regno == 2;
	always_ff @(posedge clk) begin
		if (reset) begin
			enables <= 0;
			pending <= 0;
		end else begin
			pending <= (pending & ~(ack ? data : 11'd0)) | events;
			if (request && write && regno == 1) enables <= data;
		end
	end
	assign irq = |(pending & enables);
	assign readback = regno == 0 ? pending : enables;
	assign refused = write ? regno == 0 : regno == 2;
endmodule
