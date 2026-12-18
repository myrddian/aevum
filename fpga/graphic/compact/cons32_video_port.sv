// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Compact MiSTer profile. Two related PLL clocks, two graphics ticks per guest tick.
// Requests are stable through the falling guest clock. Register the reply before
// the next rising edge. Keep the memory service running while the CPU waits.
module cons32_video_port (
	input wire clk, cpu_clk, power_reset, machine_reset,
	input wire [1:0] command,
	input wire [31:0] address,wdata,
	input wire [3:0] lanes,
	output wire selected, ready, fault, initialized,
	output wire [2:0] reason,
	output wire [31:0] rdata,
	output wire irq6,irq9,irq10,
	output v2_review_pkg::ddram_fwd_t ddram_fwd,
	input v2_review_pkg::ddram_rev_t ddram_rev,
	output v2_review_pkg::scaler_fwd_t scaler_fwd,
	input v2_review_pkg::scaler_rev_t scaler_rev
);
	import v2_review_pkg::*;
	logic [1:0] pipe;
	always_ff @(posedge clk or posedge power_reset)
		if(power_reset) pipe<=3;
		else pipe<={pipe[0],machine_reset};
	wire reset=pipe[1];
	// Transfer a falling-edge marker instead of sampling a PLL clock as data.
	logic marker = 0;
	logic cpu_sample;
	always_ff @(negedge cpu_clk) marker <= !marker;
	logic [20:0] refresh;
	// This is a clock marker only. The controller owns startup and tick acceptance.
	wire due=cpu_sample != marker;
	wire blank=refresh>=21'd1599997;
	guest_fwd_t guest_fwd;
	guest_rev_t guest_rev,reply;
	timebase_fwd_t timebase_fwd;
	timebase_rev_t timebase_rev;
	assign guest_fwd={reply.ready ? 2'd0 : command,address,lanes,wdata};
	assign timebase_fwd={due,blank};
	logic refresh_irq,start_irq,publish_irq;
	always_ff @(posedge clk) begin
		cpu_sample<=marker;
		if(!timebase_rev.gfx_ready) begin
			refresh<=0; reply<='0;
			refresh_irq<=0; start_irq<=0; publish_irq<=0;
		end else if(due) begin
			reply<=guest_rev;
			refresh_irq<=timebase_rev.irq6;
			start_irq<=timebase_rev.irq9;
			publish_irq<=timebase_rev.irq10;
			if(!blank || timebase_rev.irq6)
				refresh<=blank ? refresh-21'd1599997 : refresh+21'd3;
		end
	end
	assign initialized=timebase_rev.gfx_ready;
	assign selected=guest_rev.selected;
	// Only the selected transfer can withhold its acknowledgement.
	assign ready=reply.ready;
	assign reason=reply.error ? reply.reason : 3'd0;
	assign fault=reply.error && (reply.reason==0 || command==3 || |address[1:0] || lanes==0);
	wire [31:0] refused={{8{lanes[3]}},{8{lanes[2]}},{8{lanes[1]}},{8{lanes[0]}}};
	assign rdata=reply.error ? refused : reply.rdata;
	assign irq6=refresh_irq;
	assign irq9=start_irq;
	assign irq10=publish_irq;
	v2_review graphics(.clk,.reset,.guest_fwd,.guest_rev,
		.timebase_fwd,.timebase_rev,.ddram_fwd,.ddram_rev,.scaler_fwd,.scaler_rev);
endmodule
