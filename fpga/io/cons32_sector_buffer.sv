// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// The host receives into the other bank. Only a successful read publishes a complete sector.
module cons32_sector_buffer (
	input logic clk, clk_mem, reset, publish, host_write, host_sending, cpu_write,
	input logic [7:0] host_addr,
	input logic [15:0] host_data,
	input logic [6:0] cpu_addr,
	input logic [3:0] lanes,
	input logic [31:0] cpu_data,
	output wire [31:0] cpu_q,
	output wire [15:0] host_q
);
	logic bank;
	logic [127:0] valid_words;
	wire [7:0] read_addr = {bank,host_sending ? host_addr[7:1] : cpu_addr};
	wire [7:0] write_addr = host_write ? {!bank,host_addr[7:1]} : {bank,cpu_addr};
	wire [31:0] read_word;
	wire [3:0] enables;
	wire [31:0] write_data;
	cons32_io_ram storage (.clk, .clk_mem, .wr_addr(write_addr), .rd_addr(read_addr), .enables,
		.data(write_data), .q(read_word));
	genvar b;
	generate for (b=0; b<4; b=b+1) begin : bytes
		wire [7:0] guest_byte = lanes[b] ? cpu_data[8*b +: 8] : 8'd0;
		assign enables[b] = host_write ? host_addr[0] == (b/2) : cpu_write && (lanes[b] || !valid_words[cpu_addr]);
		assign write_data[8*b +: 8] = host_write ? host_data[8*(b%2) +: 8] : guest_byte;
		assign cpu_q[8*b +: 8] = lanes[b] && valid_words[cpu_addr] ? read_word[8*b +: 8] : 8'd0;
	end endgenerate
	assign host_q = !valid_words[host_addr[7:1]] ? 0 : host_addr[0] ? read_word[31:16] : read_word[15:0];
	always_ff @(posedge clk) begin
		if (reset) begin
			bank <= 0;
			valid_words <= 0;
		end else if (publish) begin
			bank <= !bank;
			valid_words <= '1;
		end else if (cpu_write) valid_words[cpu_addr] <= 1;
	end
endmodule
