// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module surface (
	input logic clk, reset, start, reserved,
	input logic [31:0] base, size, stride, flags,
	input logic pair_valid,
	input logic [47:0] pages,
	output logic busy, done,
	output logic [3:0] reason,
	output logic [24:0] extent
);
	wire [15:0] w = size[15:0];
	wire [15:0] h = size[31:16];
	wire [2:0] fmt = flags[2:0];
	wire [2:0] space = flags[6:4];
	wire [2:0] role = flags[14:12];
	wire managed = flags[9];
	wire vram = (space == 0 || managed) && role == 0;
	wire [12:0] row_bytes = fmt == 0 ? (w[12:0]+13'd7) >> 3 :
		fmt == 2 ? (w[12:0]+13'd1) >> 1 : w[12:0];
	wire malformed = reserved || |(flags & ~32'h80007377) || fmt == 1 || fmt > 3 ||
		space > 4 || (role != 0 && role != 1 && role != 3) || w == 0 || w > 4096 || h == 0 || h > 4096 ||
		stride < {19'd0,row_bytes} || (managed && space != 1 && space != 2) ||
		(role != 0 && (space != 0 || !pair_valid));
	wire [24:0] limit = role != 0 ? 25'd786432 :
		vram ? 25'd16777216 : space == 1 ? 25'd65536 : space == 2 ? 25'd16384 : 25'd32768;
	logic [2:0] phase;
	logic page;
	wire [24:0] first = {1'b0,pages[page*24+:24]};
	wire [24:0] bound = first + 25'd786432;
	logic [44:0] product, total;
	wire [11:0] rows = h[11:0] - 1'b1;
	wire overlaps = pair_valid && base[24:0] < bound && first < extent;
	assign busy = phase != 0;

	always_ff @(posedge clk) begin
		done <= 0;
		if (reset)
			phase <= 0;
		else case (phase)
			0: if (start) begin
				reason <= 0;
				extent <= 0;
				product <= rows * stride;
				phase <= 1;
			end
			1: begin
				total <= product + {13'd0,base} + {32'd0,row_bytes};
				phase <= 2;
			end
			2: begin
				page <= 0;
				phase <= 4;
				if (flags[31]) begin
					if (malformed)
						reason <= 5;
					else if (total > {20'd0,limit})
						reason <= 6;
					else begin
						extent <= total[24:0];
						if (vram)
							phase <= 3;
					end
				end
			end
			3: begin
				page <= page + 1'b1;
				if (overlaps)
					reason <= 6;
				if (page || overlaps)
					phase <= 4;
			end
			default: begin
				done <= 1;
				phase <= 0;
			end
		endcase
	end
endmodule
