// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_lockstep (
	input logic clk, reset,
	input logic [2:0] host_command,
	input logic [31:0] host_addr, host_data,
	output logic program_accepted,
	input logic bus_ready, bus_error, bus_refused, irq, deny_own, deny_prefetch,
	input logic [7:0] refusal_reason,
	input logic [31:0] bus_rdata,
	output logic [1:0] bus_command,
	output logic [31:0] bus_addr, bus_wdata, bus_waited,
	output logic [3:0] bus_lanes,
	output logic [11:0] pc,
	output logic [2:0] phase, flags, native_length,
	output logic [3:0] fault,
	output logic [63:0] clocks, mir,
	input logic debug_m,
	input logic [7:0] debug_addr,
	output logic [31:0] debug_data, debug_stack, a_operand, m_operand,
	output logic [31:0] npc, ir_address, operand, tos, nos, dsp, rsp, ds_limit, ds_base, rs_limit, rs_base,
	output logic [31:0] fault_address, fault_pc, fault_count, fault_first, fault_kind, fault_reply, fault_cause,
	output logic [31:0] clock_high_latch,
	output logic [63:0] native_count,
	output logic [9:0] last_dispatch,
	output logic [7:0] ir,
	output logic [6:0] buffered,
	output logic [5:0] return_depth,
	output logic [1:0] queued,
	output logic native_mode, operand_valid, ie, fault_vector, fault_control,
	output logic [1:0] event_code
);
	// Model the external bus drivers. Compare the actual shared pins at each bus edge.
	tri [31:0] address, data;
	wire host_owns_bus = host_command != 0;
	assign address = host_owns_bus ? host_addr : 32'bz;
	assign data = host_owns_bus ? host_data : bus_command == 1 ? bus_rdata : 32'bz;
	wire bad_refusal = bus_refused && (refusal_reason == 0 || refusal_reason > 7);
	wire [3:0] reply = bus_error || bad_refusal ? 4'h8 : bus_refused ? {1'b0,refusal_reason[2:0]} : 0;
	cons32_processor chip (
		.clk, .reset, .irq, .bus_ready, .deny_own, .deny_prefetch, .bus_reply(reply),
		.host_command, .address, .data, .bus_command, .bus_lanes, .program_accepted, .stopped()
	);
	assign bus_addr = bus_command == 0 ? 0 : address;
	assign bus_wdata = bus_command == 2 ? data : 0;
	assign bus_waited = chip.core.bus_waited;
	assign phase = chip.core.phase;
	assign event_code = chip.core.event_code;

	assign pc = chip.core.pc;
	assign flags = chip.core.flags;
	assign native_length = chip.core.native_length;
	assign fault = chip.core.fault;
	assign clocks = chip.core.clocks;
	assign mir = chip.core.mir;
	assign npc = chip.core.npc;
	assign ir_address = chip.core.ir_address;
	assign operand = chip.core.operand;
	assign tos = chip.core.tos;
	assign nos = chip.core.nos;
	assign dsp = chip.core.dsp;
	assign rsp = chip.core.rsp;
	assign ds_limit = chip.core.ds_limit;
	assign ds_base = chip.core.ds_base;
	assign rs_limit = chip.core.rs_limit;
	assign rs_base = chip.core.rs_base;
	assign fault_address = chip.core.fault_address;
	assign fault_pc = chip.core.fault_pc;
	assign fault_count = chip.core.fault_count;
	assign fault_first = chip.core.fault_first;
	assign fault_kind = chip.core.fault_kind;
	assign fault_reply = chip.core.fault_reply;
	assign fault_cause = chip.core.fault_cause;
	assign clock_high_latch = chip.core.clock_high_latch;
	assign native_count = chip.core.native_count;
	assign last_dispatch = chip.core.last_dispatch;
	assign ir = chip.core.ir;
	assign buffered = chip.core.buffered;
	assign return_depth = chip.core.return_depth;
	assign queued = chip.core.queued;
	assign native_mode = chip.core.native_mode;
	assign operand_valid = chip.core.operand_valid;
	assign ie = chip.core.ie;
	assign fault_vector = chip.core.fault_vector;
	assign fault_control = chip.core.fault_control;
	assign a_operand = chip.core.a_operand;
	assign m_operand = chip.core.m_operand;

	assign debug_data = debug_m ?
		(debug_addr < 16 && chip.core.m_valid[debug_addr[3:0]] ? chip.core.m_regs[debug_addr[3:0]] : 0) :
		(chip.core.a_valid[debug_addr] ? chip.core.a_regs[debug_addr] : 0);

	// Observe the indexed RAM copy and its outstanding coherent write between rising edges.
	wire [5:0] depth = debug_addr[5:0];
	wire [5:0] slot = dsp[7:2] + depth;
	wire forwarded = chip.core.stack_unit.snoop_pending && slot == chip.core.stack_unit.pending_slot;
	assign debug_stack = {1'b0,depth} >= buffered ? 0 : depth == 0 ? tos :
		forwarded ? chip.core.stack_unit.pending_data : chip.core.stack_unit.indexed_port.entries[slot];
endmodule
