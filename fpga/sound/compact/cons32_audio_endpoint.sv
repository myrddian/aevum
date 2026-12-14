// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Decoded F005Bxxx peripheral. Only the register port sees bus requests.
// Tick, synth, sample transfers and publication run through CPU stalls.
module cons32_audio_endpoint (
	input logic clk, clk_mem, reset, guest_edge, request, write,
	input logic [11:0] offset,
	input logic [31:0] data,
	output wire ready, error, irq, tick,
	output wire [2:0] refusal,
	output wire [31:0] rdata,
	output wire signed [15:0] left, right,
	output wire aux_valid, aux_write,
	output wire [18:0] aux_word,
	output wire [31:0] aux_data,
	input logic aux_accept, aux_reply, aux_other,
	input logic [31:0] aux_q
);
	wire [3:0] regno = offset[5:2];
	wire [2:0] index = offset[8:6];
	wire synth = offset[11:9] == 2 && regno < 10;
	wire pcm = offset < 32 || (offset >= 256 && offset < 1024 && regno != 3);
	wire [7:0] valid, rises, signs, route;
	wire [31:0] voice_q [8];
	wire signed [15:0] waves [8];
	wire [7:0] levels [8], vols [8], pans [8];
	logic [40:0] captured [8];
	wire [2:0] oscillator;
	wire [40:0] synth_sample = captured[oscillator];
	genvar i;
	generate for (i=0; i<8; i++) begin : voices
		cons32_voice voice (.clk,.reset,.frame(tick),
			.wr(request && write && synth && regno < 8 && index == i),.regno,.data,
			.prev_rise(rises[(i+7)%8]),.prev_sign(signs[(i+7)%8]),
			.rise(rises[i]),.phase_sign(signs[i]),.valid(valid[i]),.readback(voice_q[i]),
			.amplitude(waves[i]),.envelope(levels[i]),.volume(vols[i]),.pan(pans[i]),.filtered(route[i]));
		always_ff @(posedge clk) if (tick)
			captured[i] <= {waves[i],levels[i],vols[i],pans[i],route[i]};
	end endgenerate

	wire pcm_ready, pcm_bad;
	wire [31:0] pcm_q;
	gus_device samples (.clk,.clk_mem,.reset,.guest_edge,.request(request && pcm),.write,.offset,.data,
		.ready(pcm_ready),.error(pcm_bad),.irq,.tick,.rdata(pcm_q),.left,.right,
		.oscillator,.synth_sample,.aux_valid,.aux_write,.aux_word,.aux_data,
		.aux_accept,.aux_reply,.aux_other,.aux_q);
	assign ready = pcm ? pcm_ready : request;
	assign error = request && !synth && !pcm;
	assign refusal = !write || !request ? 3'd0 :
		synth ? (regno >= 8 ? 3'd1 : valid[index] ? 3'd0 : 3'd3) :
		pcm && pcm_bad ? (offset >= 256 && (regno == 8 || regno == 11) ? 3'd1 : 3'd3) : 3'd0;
	assign rdata = synth ? voice_q[index] : pcm ? pcm_q : 0;
endmodule
