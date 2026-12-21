// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Rising-edge, one 64 MHz domain. See spec/devices/synth-dsp-v2.md.
module cons32_synth (
	input logic clk, reset, tick, accept, writing,
	input logic [11:0] offset,
	input logic [31:0] data,
	// A separate copy of data for the setup-word check keeps the bus_data
	// capture on its own wire, so hold padding cannot delay this check.
	input logic [31:0] shape_word,
	output logic [31:0] q,
	output logic [2:0] refusal,
	output wire signed [21:0] left, right, send
);
	localparam [2:0] FACTORY=0, STOPPED=1, LOADING=2, PRIME=3, RUNNING=4, FAILED=5;
	localparam [3:0] STOP=1, BEGIN_LOAD=2, COMMIT=3, RUN=4, APPLY=5, QUIET=6, RESTORE=7, DROP=8;
	localparam [1:0] CTRL=0, BODY=1, FX=2, DONE=3;
	logic [11:0] bus_addr;
	logic [31:0] bus_data;
	always_ff @(posedge clk) begin
		bus_addr <= offset;
		bus_data <= data;
	end
	logic [2:0] mode;
	logic [3:0] pending;
	logic [31:0] shape, patch_id, generation, ticks;
	logic installed, have_shape, have_id;
	logic [15:0] serial;
	logic [13:0] cursor;
	logic [5:0] staged, edits;
	logic page;
	logic [4:0] prime_ticks;
	logic [15:0] age;
	logic [14:0] ring;
	logic [10:0] cost;
	logic [21:0] fault, failure;
	logic [1:0] section;
	logic factory_busy;
	logic [31:0] factory_q;
	wire extended = shape[31];
	wire [8:0] length = {1'b0,shape[7:0]}+9'd1;
	wire [5:0] voices = {1'b0,shape[12:8]}+6'd1;
	wire [9:0] controls = {shape[23:16],2'b0};
	wire [8:0] effects = {shape[30:24],2'b0};
	wire [13:0] limit = extended ? 14'd8960 : 14'd1024;
	wire [2:0] stride = voices==4 ? 6 : voices==8 ? 5 : voices<=16 ? 4 : 3;
	wire [8:0] extent = 9'(voices) << stride;
	wire legacy = bus_addr[11:9]==2 && bus_addr[5:2]<10;
	wire dsp = bus_addr>=12'h600 && bus_addr<=12'h62c;
	wire command = bus_addr==12'h604;
	wire wr = accept && writing && refusal==0;
	wire [3:0] cmd = bus_data[3:0];
	wire post_cmd = wr && command;
	wire image_wr = wr && bus_addr==12'h614;
	wire param_wr = wr && bus_addr==12'h618;
	wire [21:0] observed = failure!=0 ? failure :
		((mode==RUNNING && (section!=DONE || age<16'd1392)) ||
		 (mode==FACTORY && factory_busy)) ? 22'd3 : 22'd0;
	wire bad_frame = (mode==RUNNING || mode==FACTORY) && observed!=0;
	wire silence = pending==STOP || pending==QUIET || pending==RESTORE || pending==RUN;
	wire launch = tick && (!silence || (pending==RUN && mode==PRIME)) && !bad_frame && (mode==RUNNING ||
		(mode==PRIME && prime_ticks==1));
	wire boot = tick && pending==RUN && mode!=PRIME && !bad_frame;
	wire factory_clear = reset || mode!=FACTORY || (tick && silence);
	wire live = !silence && !bad_frame && !reset;
	wire regno_ok;
	wire factory_wr = accept && writing && legacy && regno_ok &&
		mode==FACTORY && pending==0;
	logic [31:0] instruction;
	logic [31:0] defaults_q, edit_q;
	logic [10:0] issues;
	logic [8:0] pc;
	logic [4:0] voice;
	logic valid, first;
	logic [1:0] part;
	logic [8:0] word_pc;
	logic [4:0] who;
	logic [4:0] gap;
	wire [7:0] op_id = {2'b0,instruction[31:26]};
	logic [7:0] reason;
	wire [7:0] base = 8'(who)<<stride;
	wire [5:0] local_mask = (6'd1<<stride)-6'd1;
	wire [16:0] imm = instruction[16:0];
	wire in_body = part==BODY;
	wire fused = op_id==28 || op_id==29;
	wire [7:0] pi = fused ? imm[13:6] : imm[7:0];
	wire [8:0] si = in_body ? {1'b0,base | {2'b0,imm[5:0]}} :
		{1'b1,1'b0,part==FX,who[1:0],imm[3:0]};
	wire [8:0] state_index = op_id==31 ? {3'b100,imm[5:0]} : si;
	wire [7:0] param_index = in_body ? base | pi : pi;
	wire execute = valid && mode==RUNNING && !tick;
	wire good = execute && reason==0;

	`include "host.svh"
	`include "scheduler.svh"
	`include "factory.svh"
	`include "pipeline.svh"
endmodule
