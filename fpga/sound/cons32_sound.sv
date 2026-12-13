// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_sound (
	input logic clk, clk_mem, guest_edge, reset, advance,
	input logic [1:0] cmd,
	input logic [11:0] offset,
	input logic [3:0] lanes,
	input logic [31:0] data, ram_q, ingress,
	output logic [31:0] readback,
	output wire error,
	output wire [17:0] sample_phase,
	output logic [2:0] refusal,
	output logic [18:0] cursor,
	output wire seek, ram_wr, ram_rd, frame, sound_irq,
	output wire [20:0] point [8],
	output wire [7:0] playing, wide,
	input logic [15:0] samples [8],
	input logic samples_ready,
	output wire signed [15:0] left, right
);
	wire [3:0] regno = offset[5:2];
	wire [2:0] index = offset[8:6];
	wire channel = offset[11:8] == 1 || offset[11:8] == 2;
	wire [2:0] ch = index - 3'd4;
	wire voice = offset[11:9] == 2;
	wire global_reg = offset <= 'h018;
	wire mapped = offset[1:0] == 0 && (global_reg || (channel && regno <= 8) || (voice && regno <= 9));
	assign error = cmd != 0 && (!mapped || cmd == 3 || lanes == 0);
	wire candidate = advance && !reset && cmd == 2 && mapped && lanes == 15;
	wire chan_valid;
	wire [7:0] voice_valid, events, rises, signs;
	wire [31:0] chan_q, voice_q[8];
	wire [15:0] amps[8];
	wire [7:0] env[8], volume[16], pan[16];
	wire [15:0] route;
	logic [15:0] master;
	logic [7:0] status;
	logic [10:0] cutoff;
	logic [3:0] resonance;
	logic [2:0] mode;
	logic [17:0] accumulator;
	logic [8:0] publish_in;
	assign sample_phase = accumulator;
	// 441/160000 is exactly 44100/16000000.
	assign frame = advance && !reset && accumulator >= 18'd159559;
	// Release the captured stereo pair one sample period later, including after CPU HALT.
	always_ff @(posedge clk) begin
		if (reset) publish_in <= 0;
		else if (frame) publish_in <= accumulator >= 18'd159917 ? 9'd362 : 9'd363;
		else if (publish_in != 0) publish_in <= publish_in - 1'b1;
	end
	wire [7:0] pcm_volume[8], pcm_pan[8];
	cons32_pcm_channels pcm (.clk_mem, .guest_edge, .reset, .frame, .wr(candidate && channel),
		.channel(ch), .regno, .data, .readback(chan_q), .valid(chan_valid), .playing, .wide,
		.filtered(route[7:0]), .end_irq(events), .point_addr(point), .volume(pcm_volume), .pan(pcm_pan));
	genvar lane;
	generate for (lane=0; lane<8; lane=lane+1) begin : source
		localparam integer i = lane;
		assign volume[i] = pcm_volume[i];
		assign pan[i] = pcm_pan[i];
		cons32_voice synth (.clk, .reset, .frame, .wr(candidate && voice && index == i), .regno, .data,
			.prev_rise(rises[(i+7)%8]), .prev_sign(signs[(i+7)%8]), .rise(rises[i]),
			.phase_sign(signs[i]), .valid(voice_valid[i]), .readback(voice_q[i]), .amplitude(amps[i]),
			.envelope(env[i]), .volume(volume[8+i]), .pan(pan[8+i]), .filtered(route[8+i]));
	end endgenerate
	wire global_ok = offset == 0 ? data < 'h200000 && data[1:0] == 0 :
	                 offset == 'h10 ? data <= 2047 : offset == 'h14 ? data <= 15 : offset != 'h18 || data <= 7;
	always_comb begin
		refusal = 0;
		if (cmd != 0 && !error && lanes != 15) refusal = 2;
		else if (cmd == 2 && !error) begin
			if ((voice || channel) && regno >= 8) refusal = 1;
			else if (!(voice ? voice_valid[index] : channel ? chan_valid : global_ok)) refusal = 3;
		end
	end
	wire global_write = candidate && global_reg && global_ok;
	wire [15:0] next_master = global_write && offset == 8 ? data[15:0] : master;
	wire [10:0] next_cutoff = global_write && offset == 16 ? data[10:0] : cutoff;
	wire [3:0] next_resonance = global_write && offset == 20 ? data[3:0] : resonance;
	wire [2:0] next_mode = global_write && offset == 24 ? data[2:0] : mode;
	assign seek = global_write && offset == 0;
	assign ram_rd = advance && !reset && cmd == 1 && offset == 4 && lanes == 15;
	assign ram_wr = global_write && offset == 4;
	assign sound_irq = |events;
	always_ff @(posedge clk) begin
		if (reset) begin
			cursor <= 0;
			accumulator <= 0;
			status <= 0;
		end else if (advance) begin
			if (seek) cursor <= data[20:2];
			else if (ram_rd || ram_wr) cursor <= cursor + 19'd1;
			accumulator <= frame ? accumulator - 18'd159559 : accumulator + 18'd441;
			status <= (global_write && offset == 12 ? status & ~data[7:0] : status) | events;
		end
		master <= reset ? 16'hffff : next_master;
		cutoff <= reset ? 0 : next_cutoff;
		resonance <= reset ? 0 : next_resonance;
		mode <= reset ? 0 : next_mode;
	end
	always_comb begin
		readback = 0;
		if (cmd == 1 && mapped && lanes == 15) begin
			if (channel) readback = chan_q;
			else if (voice) readback = voice_q[index];
			else case (offset)
				0: readback[20:2] = cursor;
				4: readback = ram_q;
				8: readback[15:0] = master;
				12: readback[7:0] = status;
				16: readback[10:0] = cutoff;
				20: readback[3:0] = resonance;
				24: readback[2:0] = mode;
				default: ;
			endcase
		end
	end
	cons32_sound_mix mix (.clk, .reset, .frame, .publish(publish_in == 1), .samples_ready,
		.samples, .voice_amp(amps), .env,
		.volume, .pan, .route, .cutoff(next_cutoff), .resonance(next_resonance), .mode(next_mode),
		.master(next_master), .ingress, .left, .right);
endmodule
