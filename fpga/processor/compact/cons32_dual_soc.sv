// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_dual_soc #(parameter integer RAM_BITS = 24) (
	input logic clk, reset, cold, irq, download, wr, boot_hold, output wire event_irq, advance,
	input logic [26:0] file_address,
	input logic [15:0] file_data,
	output wire loaded,
	output wire [2:0] phase,
	output wire [31:0] address, wdata,
	output wire [1:0] command, waited,
	output wire [3:0] lanes,
	input logic [31:0] rdata,
	input logic ready, bus_fault,
	input logic [2:0] bus_refusal
);
	wire control_we, dispatch_we, accepted;
	wire [11:0] program_addr;
	wire [63:0] program_data;
	cons32_download loader (.clk, .reset(cold), .download, .wr, .address(file_address), .data(file_data),
		.accepted, .loaded, .control_we, .dispatch_we, .program_addr, .program_data);

	assign advance = !reset && !boot_hold && !download && phase != 3 && phase != 4;
	wire prefetch_hold, next_busy, stopping, list_owner, hold_cpu, cpu_ready, cpu_error;
	wire [31:0] cpu_addr, cpu_data, cpu_waited, cpu_q;
	wire [1:0] cpu_cmd;
	wire [3:0] cpu_lanes;
	wire [2:0] local_refusal;
	wire [2:0] reason = !list_owner && command != 0 ? bus_refusal : local_refusal;
	wire dma_store = advance && list_owner && ready && !bus_fault && bus_refusal == 0 &&
	                 command == 2 && (address >> RAM_BITS) == 0;
	wire [1:0] cpu_age = cpu_waited >= 3 ? 2'd3 : cpu_waited[1:0];

	cons32_cpu #(.ARBITRATED_BUS(1),.RAM_BITS(RAM_BITS)) cpu (.clk, .reset, .host_hold(download || boot_hold), .irq,
		.edge_time(64'd0),
		.control_we, .dispatch_we, .program_addr, .program_data, .program_accepted(accepted),
		.bus_ready(cpu_ready), .bus_error(cpu_error), .bus_refused(|reason), .refusal_reason({5'd0,reason}),
		.bus_rdata(cpu_q), .deny_own(hold_cpu), .deny_prefetch(prefetch_hold),
		.next_edge(), .next_busy, .stopping, .continue_fetch(),
		.bus_extra(96'd0),.bus_mask(4'd0),.probe(1'b0),.probe_clean(1'b0),.snoop_line(1'b1),.probe_mask(),.probe_data(),
		.probe_tag(),.probe_dirty(),.cache_dirty(),
		.external_write(dma_store), .external_addr(address),
		.external_length(32'd4), .phase, .event_code(),
		.bus_command(cpu_cmd), .bus_addr(cpu_addr), .bus_wdata(cpu_data), .bus_waited(cpu_waited), .bus_lanes(cpu_lanes));

		cons32_dual_cpu_port port (.clk, .reset, .advance, .event_irq, .prefetch_hold,
			.terminal_edge(stopping), .cpu_busy_next(next_busy),
			.ready, .bus_fault(bus_fault || (list_owner && |bus_refusal)), .cpu_command(cpu_cmd),
			.cpu_waited(cpu_age), .cpu_address(cpu_addr), .cpu_data, .rdata, .cpu_lanes, .list_owner,
			.cpu_hold(hold_cpu), .cpu_ready, .cpu_error, .refusal(local_refusal), .cpu_rdata(cpu_q),
			.address, .wdata, .command, .waited, .lanes);
endmodule
