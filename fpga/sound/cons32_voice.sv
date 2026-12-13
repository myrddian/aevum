// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_voice (
	input logic clk, reset, frame, wr,
	input logic [3:0] regno,
	input logic [31:0] data,
	input logic prev_rise, prev_sign,
	output wire rise, phase_sign, valid,
	output logic [31:0] readback,
	output wire signed [15:0] amplitude,
	output wire [7:0] envelope, volume, pan,
	output wire filtered
);
	logic [23:0] phase, freq;
	logic [22:0] noise;
	logic [11:0] pw;
	logic [7:0] control, ad, sr, vol, balance, osc;
	logic route;
	wire [7:0] env_read;
	assign valid = regno == 0 ? data <= 'hffffff : regno == 1 ? data <= 'hfff :
	               regno == 7 ? data <= 1 : regno <= 6 && data <= 255;
	wire write_reg = wr && valid;
	wire [23:0] f = write_reg && regno == 0 ? data[23:0] : freq;
	wire [11:0] width_reg = write_reg && regno == 1 ? data[11:0] : pw;
	wire [7:0] ctl = write_reg && regno == 2 ? data[7:0] : control;
	wire [7:0] next_ad = write_reg && regno == 3 ? data[7:0] : ad;
	wire [7:0] next_sr = write_reg && regno == 4 ? data[7:0] : sr;
	assign volume = write_reg && regno == 5 ? data[7:0] : vol;
	assign pan = write_reg && regno == 6 ? data[7:0] : balance;
	assign filtered = write_reg && regno == 7 ? data[0] : route;
	wire [23:0] advanced = ctl[3] ? 0 : phase + f;
	assign rise = !phase[23] && advanced[23];
	wire [23:0] synced = ctl[1] && prev_rise ? 0 : advanced;
	assign phase_sign = synced[23];
	wire [22:0] shifted = {noise[21:0],noise[22] ^ noise[17]};
	wire [22:0] next_noise = ctl[3] ? 23'h7fffff : !phase[19] && advanced[19] ? shifted : noise;
	logic [11:0] wave;
	wire active = ctl[7:4] == 1 || ctl[7:4] == 2 || ctl[7:4] == 4 || ctl[7:4] == 8;
	always_comb begin
		case (ctl[7:4])
			1: wave = synced[22:11] ^ {12{synced[23] ^ (ctl[2] && prev_sign)}};
			2: wave = synced[23:12];
			4: wave = synced[23:12] >= width_reg ? 12'hfff : 0;
			8: wave = next_noise[22:11];
			default: wave = 0;
		endcase
	end
	assign amplitude = active ? {~wave[11],wave[10:0],4'b0} : 0;
	cons32_envelope env (.clk, .reset, .frame, .gate_change(ctl[0] != control[0]), .gate(ctl[0]),
		.rates_write(write_reg && (regno == 3 || regno == 4)), .ad, .sr, .next_ad, .next_sr,
		.level(env_read), .frame_level(envelope));

	always_ff @(posedge clk) begin
		freq <= reset ? 0 : f;
		pw <= reset ? 0 : width_reg;
		control <= reset ? 0 : ctl;
		ad <= reset ? 0 : next_ad;
		sr <= reset ? 0 : next_sr;
		vol <= reset ? 0 : volume;
		balance <= reset ? 0 : pan;
		route <= !reset && filtered;
		if (reset || frame) begin
			phase <= reset ? 0 : synced;
			osc <= reset ? 0 : wave[11:4];
			noise <= reset ? 23'h7fffff : next_noise;
		end
	end
	always_comb begin
		readback = 0;
		case (regno)
			0: readback[23:0] = freq;
			1: readback[11:0] = pw;
			2: readback[7:0] = control;
			3: readback[7:0] = ad;
			4: readback[7:0] = sr;
			5: readback[7:0] = vol;
			6: readback[7:0] = balance;
			7: readback[0] = route;
			8: readback[7:0] = env_read;
			9: readback[7:0] = osc;
			default: ;
		endcase
	end
endmodule
