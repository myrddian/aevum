// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_ram_bus #(parameter integer RAM_BITS = 24, ROM_BITS = 0,
	parameter bit BUS_AGE = 0, REGISTERED_STORE = 0) (
	input logic cpu_clk, reset, hold, initialized, rom_upload,
	input logic external_age,
	input logic [1:0] age, command,
	input logic [31:0] address, memory_data,
	input logic [3:0] lanes,
	output logic ready, error, start_read, finish_write,
	output logic [31:0] rdata
);
	logic local_wait, local_rom_wait;
	wire from_bus = BUS_AGE && external_age;
	wire rom = ROM_BITS != 0 && address[31:17] == 15'h7fff && address[16:0] < (1 << ROM_BITS);
	wire selected = initialized && !reset && !hold && command != 0;
	wire bad = (address[31:RAM_BITS] != 0 && !rom) || (rom && command == 2 && !rom_upload) ||
	           address[1:0] != 0 || lanes == 0 || command == 3;
	// A redirected prefetch can start immediately after cancelling its predecessor.
	wire waited = from_bus ? (rom && command == 1 ? age >= 2 : age != 0) : local_wait;
	wire rom_wait = from_bus ? age != 0 : local_rom_wait;
	// CSC and loader stores arrive fully registered. Only the main RAM slot
	// can accept them immediately. The controller still owns backpressure.
	wire eligible = waited || (REGISTERED_STORE && from_bus && !rom_upload && command == 2);
	assign ready = selected && (bad || eligible);
	assign error = selected && bad;
	assign start_read = selected && !bad && !waited && (!rom || rom_wait) && command == 1;
	assign finish_write = selected && !bad && eligible && command == 2;
	wire [31:0] mask = {{8{lanes[3]}}, {8{lanes[2]}}, {8{lanes[1]}}, {8{lanes[0]}}};
	assign rdata = ready && !bad && command == 1 ? memory_data & mask : 0;

	always_ff @(posedge cpu_clk) begin
		if (!initialized || reset) begin
			local_wait <= 0;
			local_rom_wait <= 0;
		end else if (!hold) begin
			local_wait <= selected && !bad && !waited && (!rom || command == 2 || rom_wait);
			local_rom_wait <= selected && rom && !bad && command == 1 && !waited && !rom_wait;
		end
	end
endmodule
