// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Capture one architectural frame. Share the source arithmetic over the following guest clocks.
module cons32_sound_mix (
	input logic clk, reset, frame, publish, samples_ready,
	input logic [15:0] samples [8],
	input logic [15:0] voice_amp [8],
	input logic [7:0] env [8],
	input logic [7:0] volume [16],
	input logic [7:0] pan [16],
	input logic [15:0] route,
	input logic [10:0] cutoff,
	input logic [3:0] resonance,
	input logic [2:0] mode,
	input logic [15:0] master,
	input logic [31:0] ingress,
	output logic signed [15:0] left, right
);
	typedef enum logic [3:0] {IDLE, WAIT_RAM, SOURCE, VOLUME, PAN_L, PAN_R, LOW, HIGH, BAND, OUT_L, OUT_R} state_t;
	state_t state;
	logic [3:0] lane;
	logic [15:0] amps[8], sample_latch[8];
	logic [7:0] levels[8], vols[16], pans[16];
	logic [15:0] routes, masters;
	logic [10:0] cut;
	logic [3:0] res;
	logic [2:0] modes;
	logic signed [21:0] dry_l, dry_r, wet, low, band;
	logic signed [23:0] high_value, scaled;
	logic signed [15:0] next_left, next_right;
	logic signed [23:0] x;
	logic signed [17:0] gain;
	wire signed [41:0] product = x * gain;
	wire signed [23:0] by256 = 24'(product >>> 8);
	wire signed [23:0] by65536 = 24'(product >>> 16);
	function automatic signed [15:0] sat16(input logic signed [23:0] v);
		return v > 32767 ? 16'sh7fff : v < -32768 ? 16'sh8000 : v[15:0];
	endfunction
	function automatic signed [21:0] sat_filter(input logic signed [23:0] v);
		return v > 1048576 ? 22'sd1048576 : v < -1048576 ? -22'sd1048576 : v[21:0];
	endfunction
	wire signed [23:0] filter_sum = (modes[0] ? 24'(low) : 24'sd0) +
	                                (modes[1] ? 24'(band) : 24'sd0) + (modes[2] ? high_value : 24'sd0);
	wire signed [15:0] filtered = sat16(filter_sum);

	always_comb begin
		x = scaled;
		gain = 0;
		case (state)
			SOURCE: begin
				x = 24'($signed(amps[lane[2:0]]));
				gain = 18'({1'b0,levels[lane[2:0]]});
			end
			VOLUME: gain = 18'({1'b0,vols[lane]});
			PAN_L: gain = 18'({1'b0,~pans[lane]});
			PAN_R: gain = 18'({1'b0,pans[lane]});
			LOW,BAND: begin
				gain = 18'sd64 + $signed({2'b0,cut,5'b0});
				x = state == LOW ? 24'(band) : high_value;
			end
			HIGH: begin
				gain = 18'sd65536 - ($signed({2'b0,res,12'b0}) - $signed({6'b0,res,8'b0}));
				x = 24'(band);
			end
			OUT_L,OUT_R: begin
				x = (state == OUT_L ? 24'(dry_l) : 24'(dry_r)) + 24'(filtered);
				gain = state == OUT_L ? 18'({1'b0,masters[7:0]}) : 18'({1'b0,masters[15:8]});
			end
			default: ;
		endcase
	end
	always_ff @(posedge clk) begin
		if (frame) begin
			for (int i=0; i<8; i++) begin
				amps[i] <= voice_amp[i];
				levels[i] <= env[i];
			end
			for (int i=0; i<16; i++) begin
				vols[i] <= volume[i];
				pans[i] <= pan[i];
			end
			routes <= route;
			masters <= master;
			cut <= cutoff;
			res <= resonance;
			modes <= mode;
		end
		if (samples_ready) begin
			for (int i=0; i<8; i++) sample_latch[i] <= samples[i];
		end
	end
	always_ff @(posedge clk) begin
		if (reset) begin
			state <= IDLE;
			low <= 0;
			band <= 0;

			next_left <= 0;
			next_right <= 0;
		end else if (frame) begin

			dry_l <= 22'($signed(ingress[15:0]));
			dry_r <= 22'($signed(ingress[31:16]));
			wet <= 0;
			lane <= 0;
			state <= WAIT_RAM;
		end else case (state)
			WAIT_RAM: if (samples_ready) state <= SOURCE;
			SOURCE: begin
				scaled <= lane[3] ? by256 : 24'($signed(sample_latch[lane[2:0]]));
				state <= VOLUME;
			end
			VOLUME: begin
				scaled <= by256;
				if (routes[lane]) wet <= wet + 22'(by256);
				state <= PAN_L;
			end
			PAN_L: begin
				if (!routes[lane]) dry_l <= dry_l + 22'(by256);
				state <= PAN_R;
			end
			PAN_R: begin
				if (!routes[lane]) dry_r <= dry_r + 22'(by256);
				state <= lane == 15 ? LOW : SOURCE;
				lane <= lane + 4'd1;
			end
			LOW: begin
				low <= sat_filter(24'(low) + by65536);
				state <= HIGH;
			end
			HIGH: begin
				high_value <= 24'(wet) - 24'(low) - by65536;
				state <= BAND;
			end
			BAND: begin
				band <= sat_filter(24'(band) + by65536);
				state <= OUT_L;
			end
			OUT_L: begin
				next_left <= sat16(by256);
				state <= OUT_R;
			end
			OUT_R: begin
				next_right <= sat16(by256);
				state <= IDLE;
			end
			default: ;
		endcase
	end
	always_ff @(posedge clk) begin
		if (reset || publish) begin
			left <= reset ? 0 : next_left;
			right <= reset ? 0 : next_right;
		end
	end
endmodule
