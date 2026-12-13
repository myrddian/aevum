// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// MiSTer supplies PS/2 relative deltas. CONS-32 consumes absolute guest coordinates.
module cons32_mouse (
	input logic clk, reset, accept,
	input logic [24:0] packet,
	output wire valid,
	output wire [31:0] word
);
	logic toggle, motion;
	logic [9:0] x, y;
	logic [2:0] buttons, reported;
	wire [2:0] changes = buttons ^ reported;
	wire [1:0] bitno = changes[0] ? 0 : changes[1] ? 1 : 2;
	wire [7:0] button = bitno == 0 ? 1 : bitno == 1 ? 3 : 2;
	wire signed [11:0] dx = $signed({{4{packet[4]}},packet[15:8]});
	wire signed [11:0] dy = $signed({{4{packet[5]}},packet[23:16]});
	wire signed [11:0] next_x = $signed({2'b0,x}) + dx;
	wire signed [11:0] next_y = $signed({2'b0,y}) - dy;
	assign valid = motion || changes != 0;
	assign word = motion ? {8'd2,4'd0,y,x} : {8'd3,7'd0,buttons[bitno],8'd0,button};
	always_ff @(posedge clk) begin
		toggle <= packet[24];
		if (reset) begin
			x <= 0;
			y <= 0;
			buttons <= 0;
			reported <= 0;
			motion <= 0;
		end else begin
			if (accept && motion) motion <= 0;
			else if (accept && changes != 0) reported[bitno] <= buttons[bitno];
			if (toggle != packet[24]) begin
				x <= next_x < 0 ? 0 : next_x > 639 ? 639 : next_x[9:0];
				y <= next_y < 0 ? 0 : next_y > 479 ? 479 : next_y[9:0];
				buttons <= packet[2:0];
				if (dx != 0 || dy != 0) motion <= 1;
			end
		end
	end
endmodule
