// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Decoded F005Bxxx peripheral. Only the register port sees bus requests.
// Tick, synth, sample transfers and publication run through CPU stalls.
module cons32_audio_endpoint (
	input logic clk, dsp_clk, clk_mem, reset, request, write,
	input logic [11:0] offset,
	input logic [31:0] data,
	output wire ready, error, irq,
	output wire [2:0] refusal,
	output wire [31:0] rdata,
	output wire signed [15:0] left, right,
	output wire aux_valid, aux_write,
	output wire [15:0] aux_word,
	output wire [31:0] aux_data,
	input logic aux_accept, aux_reply,
	input logic [31:0] aux_q
);
	// Stage the request and reply on rising CPU edges. Keep the PCM RAM
	// handshakes on their original path. The probe shares RAMP_STATUS.
	wire tick;
	wire [3:0] regno = offset[5:2];
	wire legacy = offset[11:9] == 2 && regno < 10;
	wire program_port = offset >= 12'h600 && offset <= 12'h62c;
	wire ramp = offset == 12'h01c;
	wire pcm = offset < 32 || (offset >= 256 && offset < 1024 && regno != 3);
	wire staged = legacy || program_port || ramp;
	wire pcm_ready, pcm_bad;
	wire [31:0] pcm_q;
	logic setup, commit_word, clear_probe, writing;
	logic [11:0] addr;
	logic [31:0] payload;
	// Keep a second copy for the synth shape check. Merging them would put
	// hold padding for bus_data on the shape check's setup path.
	(* preserve *) logic [31:0] shape_word;

	always_ff @(posedge clk) begin
		setup <= !reset && request && staged && !commit_word;
		// Refresh an answer that would straddle a tick. DSP state may
		// change at the tick, but is stable until the next acceptance.
		commit_word <= !reset && request && staged && setup && !commit_word && !tick;
		// Other PCM completions only cancel the discovery sequence. Report
		// those in the following slot, before any new staged word can retire.
		clear_probe <= !reset && pcm && !ramp && pcm_ready;
		addr <= offset;
		payload <= data;
		shape_word <= data;
		writing <= write;
	end

	// Both PLL outputs rise together every second DSP clock. Retiming
	// the toggle by one slot selects exactly that edge, even after a
	// warm reset. No clock gating or graphics-state dependency.
	logic tag = 0;
	logic [1:0] slots = 0;
	logic dsp_reset;
	always_ff @(posedge clk) tag <= !tag;
	always_ff @(posedge dsp_clk) begin
		slots <= {slots[0],tag};
		dsp_reset <= reset;
	end
	wire boundary = slots[1] != slots[0];
	wire [31:0] synth_q;
	wire [2:0] synth_reason;
	wire signed [21:0] dry_l, dry_r, send;
	logic [31:0] reply;
	logic [2:0] reason;
	// Give the CPU response mux a full cycle, including on a refusal.
	always_ff @(posedge clk) begin
		reply <= synth_q;
		reason <= synth_reason;
	end
	cons32_synth synth (.clk(dsp_clk),.reset(dsp_reset),.tick(boundary && tick),
		.accept(boundary && (commit_word || clear_probe)),.writing,
		.offset(addr),.data(payload),.shape_word,.q(synth_q),.refusal(synth_reason),
		.left(dry_l),.right(dry_r),.send);

	// A PCM memory access may delay the scan past the publication edge.
	logic signed [21:0] synth_l, synth_r, synth_send;
	always_ff @(posedge clk) if (tick) begin
		synth_l <= dry_l;
		synth_r <= dry_r;
		synth_send <= send;
	end
	gus_device samples (.clk,.clk_mem,.reset,.request(request && pcm && (!ramp || commit_word)),
		.write,.offset,.data,.ready(pcm_ready),.error(pcm_bad),.irq,.tick,.rdata(pcm_q),.left,.right,
		.synth_l,.synth_r,.synth_send,.aux_valid,.aux_write,.aux_word,.aux_data,
		.aux_accept,.aux_reply,.aux_q);
	assign ready = pcm ? pcm_ready : request && (!staged || commit_word);
	assign error = request && !staged && !pcm;
	assign refusal = !ready ? 3'd0 : staged ? reason :
		write && pcm && pcm_bad ? (offset >= 256 && (regno == 8 || regno == 11) ? 3'd1 : 3'd3) : 3'd0;
	assign rdata = staged ? (ramp ? {reply[31:12],pcm_q[11:0]} : reply) : pcm ? pcm_q : 0;
endmodule
