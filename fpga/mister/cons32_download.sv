// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// MiSTer WIDE transfers use byte addresses and little-endian 16-bit data.
module cons32_download #(parameter [15:0] IMAGE_VERSION=3) (
	input logic clk, reset, download, wr, accepted,
	input logic [26:0] address,
	input logic [15:0] data,
	output logic loaded = 0, control_we, dispatch_we,
	output logic [11:0] program_addr,
	output logic [63:0] program_data
);
	logic active = 0, invalid = 0;
	logic [15:0] next_byte;
	logic [47:0] low;
	wire [15:0] offset = address[15:0] - 16'd8;
	wire in_order = address == {11'd0, (active ? next_byte : 16'd0)};
	wire word_ok = download && wr && in_order && (!active || !invalid);
	assign control_we = word_ok && address >= 8 && address < 32776 && address[2:0] == 6;
	assign dispatch_we = word_ok && address >= 32776 && address < 34824;
	assign program_data = dispatch_we ? {48'd0, data} : {data, low};
	assign program_addr = dispatch_we ? {2'd0,offset[10:1]} : offset[14:3];

	function automatic [15:0] header(input logic [1:0] index);
		case (index)
			0: header = 16'h3343;
			1: header = 16'h5532;
			2: header = IMAGE_VERSION;
			default: header = 0;
		endcase
	endfunction

	always_ff @(posedge clk or posedge reset) begin
		if (reset) begin
			active <= 0;
			loaded <= 0;
			invalid <= 0;
			next_byte <= 0;
		end else if (download) begin
			active <= 1;
			loaded <= 0;
			if (!active) begin
				invalid <= 0;
				next_byte <= 0;
			end
			if (wr) begin
				next_byte <= address[15:0] + 16'd2;
				if (!in_order || address >= 34824 || (address < 8 && data != header(address[2:1])) ||
				    ((control_we || dispatch_we) && !accepted)) invalid <= 1;
				case (address[2:1])
					0: low[15:0] <= data;
					1: low[31:16] <= data;
					2: low[47:32] <= data;
					default: ;
				endcase
			end
		end else begin
			active <= 0;
			if (active) loaded <= !invalid && next_byte == 34824;
		end
	end
endmodule
