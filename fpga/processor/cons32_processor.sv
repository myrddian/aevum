// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_processor #(parameter bit ARBITRATED_BUS = 0) (
	input logic clk, reset, irq, bus_ready, deny_own, deny_prefetch,
	input logic [3:0] bus_reply,
	input logic [2:0] host_command,
	inout wire [31:0] address, data,
	output logic [1:0] bus_command,
	output logic [3:0] bus_lanes,
	output logic program_accepted, stopped
);
	localparam [2:0] RUN=0, CONTROL_LOW=2, CONTROL_HIGH=3, DISPATCH=4, SNOOP=5;
	wire running = host_command == RUN;
	wire [1:0] command;
	wire [3:0] lanes;
	wire [31:0] request_addr, request_data;
	wire [2:0] phase;
	assign bus_command = running ? command : 0;
	assign bus_lanes = running ? lanes : 0;
	assign stopped = phase == 3 || phase == 4;
	assign address = running && command != 0 ? request_addr : 32'bz;
	assign data = running && command == 2 ? request_data : 32'bz;

	// The loader presents a low half then a high half on consecutive held edges.
	// Only the matching high half can commit. Loading is also available during reset.
	logic low_valid = 0;
	logic [11:0] low_addr;
	logic [31:0] low_data;
	wire address_valid = address[31:12] == 0;
	always_ff @(posedge clk) begin
		low_valid <= host_command == CONTROL_LOW && address_valid;
		if (host_command == CONTROL_LOW && address_valid) begin
			low_addr <= address[11:0];
			low_data <= data;
		end
	end
	wire control_we = host_command == CONTROL_HIGH && address_valid && low_valid && address[11:0] == low_addr;
	wire dispatch_we = host_command == DISPATCH && address_valid;
	wire [63:0] program_data = dispatch_we ? {32'd0,data} : {data,low_data};
	cons32_cpu #(.ARBITRATED_BUS(ARBITRATED_BUS)) core (
		.clk, .reset, .irq, .host_hold(!running), .control_we, .dispatch_we,
		.program_addr(address[11:0]), .program_data, .program_accepted,
		.bus_ready, .bus_error(bus_reply[3]), .bus_refused(|bus_reply[2:0]), .refusal_reason({5'd0,bus_reply[2:0]}),
		.bus_rdata(data), .deny_own, .deny_prefetch, .external_write(host_command == SNOOP),
		.external_store(1'b0), .external_data(32'd0), .next_edge(), .next_busy(), .stopping(),
		.external_addr(address), .external_length(data),
		.bus_command(command), .bus_addr(request_addr), .bus_wdata(request_data), .bus_lanes(lanes),
		.phase, .bus_waited(), .event_code()
	);
endmodule
