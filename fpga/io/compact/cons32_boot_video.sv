// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// CPU-side writes mirror just the character bytes. VGA is the pre-framebuffer
// MiSTer source, independent of V2. The 80x30 text endpoint owns readback.
module cons32_boot_video (
	input wire cpu_clk, video_clk, write_text,
	input wire [10:0] word_index,
	input wire [3:0] lanes,
	input wire [31:0] data,
	output wire hs, vs, de,
	output wire [23:0] rgb
);
	logic [9:0] x = 0, y = 0;
	logic [7:0] even_char [0:1199], odd_char [0:1199];
	logic [7:0] font [0:4095];
	initial $readmemh("boot_font.hex", font);
	always_ff @(posedge cpu_clk) begin
		if (write_text && lanes[0]) even_char[word_index] <= data[7:0];
		if (write_text && lanes[2]) odd_char[word_index] <= data[23:16];
	end
	wire [10:0] read_index = y < 480 && x < 640 ?
		{1'b0,y[8:4],5'b0} + {3'b0,y[8:4],3'b0} + {5'd0,x[9:4]} : 0;
	logic [7:0] a, b, line;
	logic [3:0] row, col;
	logic [2:0] bit_no, timing, delayed;
	always_ff @(posedge video_clk) begin
		if (x == 799) begin
			x <= 0;
			y <= y == 524 ? 0 : y + 1'b1;
		end else x <= x + 1'b1;
		a <= even_char[read_index];
		b <= odd_char[read_index];
		row <= y[3:0];
		col <= x[3:0];
		line <= font[{col[3] ? b : a,row}];
		bit_no <= ~col[2:0];
		timing <= {x >= 656 && x < 752,y >= 490 && y < 492,x < 640 && y < 480};
		delayed <= timing;
	end
	assign {hs,vs,de} = delayed;
	assign rgb = de && line[bit_no] ? 24'hffffff : 24'd0;
endmodule
