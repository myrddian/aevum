// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// The core may redirect a speculative read after the fabric takes it.
// Waited restarts at zero for a new beat, even at an identical address.
module cons32_csc_cpu #(parameter integer RAM_BITS=24) (
	input wire clk_c, guest_reset, boot_hold, control_we, dispatch_we,
	// Context 15 and 16 read the machine timebase, which also steps the timers.
	input wire [63:0] edge_time,
	input wire [11:0] program_addr,
	input wire [63:0] program_data,
	output wire program_accepted,
	output wire [2:0] phase,
	output logic [1:0] cpu_cmd,
	output logic [31:0] cpu_addr,
	output logic [3:0] cpu_lanes,
	output logic [31:0] cpu_wdata,
	output logic cpu_snoop_ready,
	output logic cpu_run,
	input wire cpu_grant,
	input wire cpu_done,
	input wire [31:0] cpu_rdata,
	input wire [95:0] cpu_extra_rdata,
	input wire [3:0] cpu_line_mask,
	input wire cpu_fault,
	input wire [2:0] cpu_reason,
	input wire cpu_irq,
	input wire cpu_probe, cpu_probe_clean, cpu_snoop_line,
	output wire [3:0] cpu_probe_mask,
	output wire [127:0] cpu_probe_data,
	output wire [RAM_BITS-12:0] cpu_probe_tag,
	output wire cpu_probe_dirty, cpu_dirty,
	input wire cpu_snoop_valid,
	input wire [31:0] cpu_snoop_addr
);
	wire [1:0] command;
	wire [31:0] waited, address;
	wire continue_fetch;
	logic [31:0] ahead;
	logic first_beat;
	logic inflight, discarded, merging;
	// On a continuation acceptance the CPU starts its new wait counter
	// on this same edge. Only that first zero is a live transaction.
	wire stale=discarded || command==0 || (waited==0 && !first_beat);
	wire own_reply=cpu_done && inflight && !stale;
	wire follow=cpu_run && cpu_grant && continue_fetch;
	assign cpu_cmd=inflight ? {1'b0,follow} : command;
	assign cpu_addr=inflight ? ahead : address;
	assign cpu_snoop_ready=merging;
	wire merging_now=cpu_snoop_valid && !merging;
	wire parked=boot_hold && !inflight;
	wire deny=!cpu_grant || boot_hold;
	always_ff @(posedge clk_c) begin
		// The cache lookup takes a full edge before a reply can arrive.
		ahead<=address + 32'd4;
		first_beat<=follow;
		if (guest_reset) begin
			first_beat<=0;
			inflight<=0;
			discarded<=0;
			merging<=0;
			cpu_run<=0;
		end else begin
			merging<=merging_now;
			cpu_run<=!boot_hold && phase!=3 && phase!=4;
			if (cpu_done) begin
				inflight<=follow;
				discarded<=0;
			end else if (inflight) discarded<=stale;
			else if (cpu_grant && cpu_run && command!=0) inflight<=1;
		end
	end
	// Only the matched native stack-v6 image opts into the experimental profile.
`ifdef CONS32_SPLIT_NATIVE
	localparam bit SPLIT=1;
`else
	localparam bit SPLIT=0;
`endif
	cons32_cpu #(.ARBITRATED_BUS(1),.CSC(1),.PIPELINE(SPLIT),.WRITEBACK(SPLIT),.TIMEBASE(1),.RAM_BITS(RAM_BITS))
		cpu (.edge_time,
		.clk(clk_c),.reset(guest_reset),.host_hold(parked || cpu_snoop_valid),.irq(cpu_irq),
		.control_we,.dispatch_we,.program_addr,.program_data,.program_accepted,
		.bus_ready(own_reply),.bus_error(cpu_fault),.bus_refused(|cpu_reason),
		.refusal_reason({5'd0,cpu_reason}),.bus_rdata(cpu_rdata),.bus_extra(cpu_extra_rdata),
		.bus_mask(cpu_line_mask),.deny_own(deny),.deny_prefetch(deny),
		.next_edge(),.next_busy(),.stopping(),.continue_fetch,.external_write(merging_now),
		.probe(cpu_probe),.probe_clean(cpu_probe_clean),.snoop_line(cpu_snoop_line),
		.probe_mask(cpu_probe_mask),.probe_data(cpu_probe_data),.probe_tag(cpu_probe_tag),
		.probe_dirty(cpu_probe_dirty),.cache_dirty(cpu_dirty),
		.external_addr(cpu_snoop_addr),.external_length(32'd16),
		.phase,.event_code(),.bus_command(command),.bus_addr(address),.bus_wdata(cpu_wdata),
		.bus_waited(waited),.bus_lanes(cpu_lanes));
endmodule
