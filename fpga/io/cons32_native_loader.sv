// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Strip the C32N header, fill low RAM, then clear its unused suffix before releasing the CPU.
module cons32_native_loader #(parameter integer RAM_BITS=24, parameter bit ROM=0,
	parameter [15:0] IMAGE_VERSION=6) (
	input logic clk, cold, initialized, download, wr, ready,
	input logic [26:0] file_address,
	input logic [15:0] file_data,
	output wire stall, hold_cpu,
	output logic request = 0,
	output logic [31:0] address, data,
	output logic [3:0] lanes
);
	localparam integer HEADER = ROM ? 0 : 8;
	localparam integer LIMIT = !ROM && RAM_BITS > 21 ? (1 << RAM_BITS) - (1 << 21) : (1 << RAM_BITS);
	logic active = 0, invalid = 0, blocked = 0, clearing = 0;
	logic [26:0] expected;
	wire [26:0] payload_offset = file_address - HEADER;
	function automatic [15:0] header(input logic [1:0] n);
		case (n)
			0: return 16'h3343;
			1: return 16'h4e32;
			2: return IMAGE_VERSION;
			default: return 0;
		endcase
	endfunction
	assign stall = download && (!initialized || request);
	assign hold_cpu = download || active || blocked || clearing || request;
	always_ff @(posedge clk or posedge cold) begin
		if (cold) begin
			active <= 0;
			invalid <= 0;
			blocked <= 0;
			clearing <= 0;
			request <= 0;
			expected <= 0;
			address <= 0;
			data <= 0;
			lanes <= 0;
		end else begin
			active <= download;
			if (request && ready) begin
				request <= 0;
				if (clearing && address + 4 < (1 << RAM_BITS)) begin
					request <= 1;
					address <= address + 4;
					lanes <= 15;
				end else if (clearing) begin
					clearing <= 0;
					blocked <= 0;
				end
			end
			if (download && !active) begin
				invalid <= 0;
				blocked <= 1;
				clearing <= 0;
				expected <= 0;
			end
			if (download && wr) begin
				expected <= file_address + 2;
				if (stall || file_address != (active ? expected : 0) || file_address >= HEADER + LIMIT ||
				    (file_address < HEADER && file_data != header(file_address[2:1]))) invalid <= 1;
				else if (file_address >= HEADER && (!active || !invalid)) begin
					address <= {5'd0,payload_offset[26:2],2'b0};
					data <= {file_data,file_data};
					lanes <= file_address[1] ? 4'b1100 : 4'b0011;
					request <= 1;
				end
			end
			// MiSTer may lower download while the last write is still completing.
			if (!download && blocked && !invalid && !clearing && !request && (ROM || expected > HEADER)) begin
				data <= 0;
				address <= {5'd0,expected[26:2],2'b0} - HEADER;
				lanes <= expected[1] ? 4'b1100 : 4'b1111;
				if (expected - HEADER < (1 << RAM_BITS)) begin
					clearing <= 1;
					request <= 1;
				end else blocked <= 0;
			end
		end
	end
endmodule
