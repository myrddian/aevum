// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Fold the eight captured oscillators into the PCM accumulators before filtering.
module gus_mix (
	input logic clk, reset, start, feed, finish,
	output logic [2:0] oscillator,
	input logic [40:0] synth_sample,
	input logic signed [15:0] point, neighbour,
	input logic [15:0] fraction,
	input logic [7:0] volume, pan,
	input logic filtered,
	input logic [15:0] master,
	input logic [10:0] cutoff,
	input logic [3:0] resonance,
	input logic [2:0] mode,
	output wire busy,
	output logic signed [15:0] left, right
);
	typedef enum logic [3:0] {IDLE, SYNTH, VOLUME, PAN_L, PAN_R, LOW, HIGH, BAND, OUT_L, OUT_R} stage_t;
	stage_t stage;
	logic mixing_synth;
	wire signed [15:0] wave = synth_sample[40:25];
	wire [7:0] envelope = synth_sample[24:17];
	wire [7:0] osc_volume = synth_sample[16:9];
	wire [7:0] osc_pan = synth_sample[8:1];
	wire osc_filtered = synth_sample[0];
	wire voice_done = (stage == VOLUME && wet_path) || stage == PAN_R;
	stage_t after_voice;
	assign after_voice = !mixing_synth ? IDLE : oscillator == 7 ? LOW : SYNTH;
	logic signed [21:0] dry_l, dry_r, wet, low, band;
	logic signed [23:0] level, high_value, x;
	logic [7:0] balance, amplitude;
	logic wet_path;
	logic signed [17:0] gain;
	wire signed [41:0] product = x * gain;
	wire signed [23:0] by256 = 24'(product >>> 8);
	wire signed [23:0] by65536 = 24'(product >>> 16);
	function automatic signed [15:0] sat16(input logic signed [23:0] v);
		return v > 32767 ? 16'sh7fff : v < -32768 ? 16'sh8000 : v[15:0];
	endfunction
	function automatic signed [21:0] clamp(input logic signed [23:0] v);
		return v > 1048576 ? 22'sd1048576 : v < -1048576 ? -22'sd1048576 : v[21:0];
	endfunction
	wire signed [23:0] sum = (mode[0] ? 24'(low) : 24'sd0) +
	                         (mode[1] ? 24'(band) : 24'sd0) + (mode[2] ? high_value : 24'sd0);
	wire signed [15:0] fx = sat16(sum);
	assign busy = stage != IDLE;

	always_comb begin
		x = level;
		gain = 0;
		case (stage)
			IDLE: begin
				x = 24'(neighbour) - 24'(point);
				gain[15:0] = fraction;
			end
			SYNTH: begin
				x = 24'(wave);
				gain[7:0] = envelope;
			end
			VOLUME: gain[7:0] = amplitude;
			PAN_L: gain[7:0] = ~balance;
			PAN_R: gain[7:0] = balance;
			LOW, BAND: begin
				x = stage == LOW ? 24'(band) : high_value;
				gain = 18'sd64 + $signed({2'b0,cutoff,5'b0});
			end
			HIGH: begin
				x = 24'(band);
				gain = 18'sd65536 - ($signed({2'b0,resonance,12'b0}) - $signed({6'b0,resonance,8'b0}));
			end
			OUT_L, OUT_R: begin
				x = (stage == OUT_L ? 24'(dry_l) : 24'(dry_r)) + 24'(fx);
				gain[7:0] = stage == OUT_L ? master[7:0] : master[15:8];
			end
			default: ;
		endcase
	end

	always_ff @(posedge clk) begin
		if (reset || start) begin
			mixing_synth <= 0;
			oscillator <= 0;
		end else if (finish) mixing_synth <= 1;
		else if (mixing_synth && voice_done) oscillator <= oscillator + 1'b1;
	end

	always_ff @(posedge clk) begin
		if (reset) begin
			stage <= IDLE;
			low <= 0;
			band <= 0;
			left <= 0;
			right <= 0;
		end else case (stage)
			IDLE: if (start) begin
				dry_l <= 0;
				dry_r <= 0;
				wet <= 0;
			end else if (feed) begin
				level <= 24'(point) + by65536;
				balance <= pan;
				amplitude <= volume;
				wet_path <= filtered;
				stage <= VOLUME;
			end else if (finish) stage <= SYNTH;
			SYNTH: begin
				level <= by256;
				balance <= osc_pan;
				amplitude <= osc_volume;
				wet_path <= osc_filtered;
				stage <= VOLUME;
			end
			VOLUME: begin
				if (wet_path) begin
					wet <= wet + 22'(by256);
					stage <= after_voice;
				end else begin
					level <= by256;
					stage <= PAN_L;
				end
			end
			PAN_L: begin
				dry_l <= dry_l + 22'(by256);
				stage <= PAN_R;
			end
			PAN_R: begin
				dry_r <= dry_r + 22'(by256);
				stage <= after_voice;
			end
			LOW: begin
				low <= clamp(24'(low) + by65536);
				stage <= HIGH;
			end
			HIGH: begin
				high_value <= 24'(wet) - 24'(low) - by65536;
				stage <= BAND;
			end
			BAND: begin
				band <= clamp(24'(band) + by65536);
				stage <= OUT_L;
			end
			OUT_L: begin
				left <= sat16(by256);
				stage <= OUT_R;
			end
			OUT_R: begin
				right <= sat16(by256);
				stage <= IDLE;
			end
			default: stage <= IDLE;
		endcase
	end
endmodule
