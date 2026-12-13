// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Grant one transfer only on a free CPU slot. The FSM holds address and data through READY.
module cons32_single_cpu_port #(parameter bit WITH_WAIT = 1) (
	input logic clk, reset, advance, terminal_edge, cpu_busy_next, ready, bus_fault,
	input logic [1:0] cpu_command, cpu_waited,
	input logic [31:0] cpu_address, cpu_data, rdata, next_edge,
	input logic [3:0] cpu_lanes,
	output logic list_owner,
	output wire cpu_hold, prefetch_hold, cpu_ready, cpu_error,
	output wire [2:0] refusal,
	output wire [31:0] cpu_rdata, address, wdata,
	output wire [1:0] command, waited,
	output wire [3:0] lanes
);
	wire [1:0] dma_command;
	wire [31:0] dma_address, dma_wdata, reg_rdata;
	localparam [31:0] CHANNEL_BASE = 32'hf005e100;
	wire selected = !list_owner && cpu_address[31:7] == CHANNEL_BASE[31:7];
	wire [4:0] regno = cpu_address[6:2];
	wire known = regno <= 3 || regno == 9 || regno == 10 || (regno >= 12 && regno <= 16);
	wire malformed = !known || cpu_address[1:0] != 0 || cpu_lanes == 0 || cpu_command == 3;
	wire access_ok = selected && !malformed && cpu_lanes == 15;
	wire narrow = selected && cpu_command != 0 && !malformed && cpu_lanes != 15;
	wire [2:0] reg_refusal;
	assign refusal = narrow ? 3'd2 : reg_refusal;
	assign cpu_ready = advance && !reset && !list_owner && (selected ? cpu_command != 0 : ready);
	assign cpu_error = !list_owner && (selected ? cpu_command != 0 && malformed : bus_fault);
	wire [31:0] mask = {{8{cpu_lanes[3]}},{8{cpu_lanes[2]}},{8{cpu_lanes[1]}},{8{cpu_lanes[0]}}};
	assign cpu_rdata = !selected ? rdata : cpu_command != 1 || malformed ? 0 : narrow ? mask : reg_rdata;

	wire urgent, timed;
	cons32_single_sequencer #(.WITH_WAIT(WITH_WAIT)) sequencer (.clk, .reset, .advance, .next_edge,
		.complete(list_owner && ready), .bus_fault, .urgent, .timed,
		.reg_read(access_ok && cpu_command == 1), .reg_write(access_ok && cpu_command == 2), .regno,
		.data_in(list_owner ? rdata : cpu_data), .command(dma_command), .address(dma_address),
		.write_data(dma_wdata), .readback(reg_rdata), .refusal(reg_refusal));

	logic [1:0] age;
	wire stalled = list_owner && !ready;
	assign cpu_hold = stalled || (!list_owner && timed);
	assign prefetch_hold = cpu_hold || (!list_owner && urgent);
	always_ff @(posedge clk) begin
		if (reset) begin
			list_owner <= 0;
			age <= 0;
		end else if (advance) begin
			list_owner <= stalled || (!list_owner && !terminal_edge && !cpu_busy_next &&
			                           (cpu_command == 0 || timed || urgent) && dma_command != 0);
			age <= stalled ? (age == 3 ? age : age + 1'b1) : 0;
		end
	end
	assign command = list_owner ? dma_command : selected ? 2'd0 : cpu_command;
	assign address = list_owner ? dma_address : cpu_address;
	assign wdata = list_owner ? dma_wdata : cpu_data;
	assign waited = list_owner ? age : cpu_waited;
	assign lanes = list_owner ? 4'hf : cpu_lanes;
endmodule
