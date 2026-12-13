// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_bus #(parameter bit ARBITRATED_BUS = 0) (
	input logic clk, reset, host_hold, ready, bus_error, bus_refused,
	input logic [7:0] refusal_reason,
	input logic fault_control, halt_bus, cancel_prefetch, allow_prefetch, want_prefetch,
	input logic start_fill, start_spill, start_own,
	input logic [31:0] stack_addr, stack_data, prefetch_addr, address, m_data, rsp,
	input logic [2:0] mem,
	input logic rpush, rpop,
	output logic fill_done, spill_done, own_done, prefetch_done, failed, refused, explicit_reply,
	output logic free_after_sample, fetching, busy_next,
	output logic [1:0] command,
	output logic [3:0] lanes,
	output logic [31:0] addr, data, waited
);
	localparam [2:0] NONE=0, OWN=1, FILL=2, SPILL=3, PREFETCH=4;
	logic [2:0] owner, next_owner;
	logic [31:0] next_addr, next_data;
	logic [3:0] next_lanes;
	logic [1:0] next_command;
	assign fetching = owner == PREFETCH;
	assign fill_done = owner == FILL && ready;
	assign spill_done = owner == SPILL && ready;
	assign own_done = owner == OWN && ready;
	assign prefetch_done = fetching && ready;
	assign explicit_reply = own_done && mem != 0;
	assign refused = explicit_reply && bus_refused && !bus_error && refusal_reason >= 1 && refusal_reason <= 7;
	assign failed = owner != NONE && ready && (bus_error || (bus_refused && (!refused || fault_control)));
	assign free_after_sample = owner == NONE || ready;
	wire keep = !free_after_sample && !(fetching && cancel_prefetch);
	always_comb begin
		next_owner = NONE;
		if (!halt_bus) begin
			if (keep) next_owner = owner;
			else if (start_fill) next_owner = FILL;
			else if (start_spill) next_owner = SPILL;
			else if (start_own) next_owner = OWN;
			else if (allow_prefetch && want_prefetch) next_owner = PREFETCH;
		end
	end
	assign busy_next = next_owner != NONE;
	always_comb begin
		next_command = 0;
		next_lanes = 0;
		next_addr = 0;
		next_data = 0;
		if (next_owner != NONE) begin
			next_command = 1;
			next_lanes = 4'hf;
			case (next_owner)
				FILL: next_addr = stack_addr;
				SPILL: begin
					next_command = 2;
					next_addr = stack_addr;
					next_data = stack_data;
				end
				PREFETCH: next_addr = prefetch_addr;
				OWN: begin
					next_addr = rpop ? rsp : rpush ? rsp - 4 :
						mem >= 3 ? {address[31:2],2'b0} : address;
					if (rpush || mem == 2 || mem == 4) begin
						next_command = 2;
						next_data = rpush ? address : m_data;
					end
					if (mem == 4) begin
						next_data = {24'd0,m_data[7:0]} << {address[1:0],3'b0};
						next_lanes = 4'b0001 << address[1:0];
					end
				end
				default: ;
			endcase
		end
	end
	always_ff @(posedge clk) begin
		if (reset || (host_hold && fetching && cancel_prefetch)) begin
			owner <= NONE;
			command <= 0;
			lanes <= 0;
			addr <= 0;
			data <= 0;
			waited <= 0;
		end else if (!host_hold && (!keep || halt_bus)) begin
			owner <= next_owner;
			command <= next_command;
			lanes <= next_lanes;
			addr <= next_addr;
			data <= next_data;
			waited <= 0;
		end else if (!host_hold && (!ARBITRATED_BUS || !(&waited))) waited <= waited + 1'b1;
	end
endmodule
