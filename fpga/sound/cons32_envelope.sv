// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_envelope (
	input logic clk, reset, frame, gate_change, gate, rates_write,
	input logic [7:0] ad, sr, next_ad, next_sr,
	output logic [7:0] level, frame_level
);
	localparam [1:0] RELEASE=0, ATTACK=1, DECAY=2, SUSTAIN=3;
	logic [1:0] stage, edge_stage, frame_stage;
	logic [15:0] count, edge_count, frame_count;
	wire [7:0] sustain = {next_sr[7:4],next_sr[7:4]};

	function automatic [10:0] rate(input logic [3:0] n);
		case (n)
			0: return 1;
			1: return 2;
			2: return 3;
			3: return 5;
			4: return 8;
			5: return 12;
			6: return 17;
			7: return 24;
			8: return 34;
			9: return 48;
			10: return 68;
			11: return 96;
			12: return 136;
			13: return 272;
			14: return 692;
			default: return 1384;
		endcase
	endfunction
	function automatic [3:0] rate_index(input logic [1:0] s, input logic [7:0] a, r);
		return s == ATTACK ? a[7:4] : s == DECAY ? a[3:0] : r[3:0];
	endfunction

	always_comb begin
		edge_stage = stage;
		edge_count = count;
		if (gate_change) begin
			edge_stage = !gate ? RELEASE : level == 255 ? DECAY : ATTACK;
			edge_count = 0;
		end else if (rates_write) begin
			if (stage == SUSTAIN && level > sustain) edge_stage = DECAY;
			if (stage == DECAY && level <= sustain) edge_stage = SUSTAIN;
			if (edge_stage != stage || rate_index(stage,ad,sr) != rate_index(stage,next_ad,next_sr))
				edge_count = 0;
		end
	end

	wire [2:0] shift = edge_stage == ATTACK ? 0 : level <= 8 ? 5 : level <= 16 ? 4 :
	                   level <= 32 ? 3 : level <= 64 ? 2 : level <= 128 ? 1 : 0;
	wire [15:0] period = 16'(rate(rate_index(edge_stage,next_ad,next_sr))) << shift;
	always_comb begin
		frame_stage = edge_stage;
		frame_count = edge_count;
		frame_level = level;
		if (frame && edge_stage != SUSTAIN && !(edge_stage == RELEASE && level == 0)) begin
			if (edge_stage == DECAY && level <= sustain) begin
				frame_stage = SUSTAIN;
				frame_count = 0;
			end else if (edge_count + 16'd1 < period) frame_count = edge_count + 16'd1;
			else begin
				frame_count = 0;
				frame_level = edge_stage == ATTACK ? level + 8'd1 : level - 8'd1;
				if (edge_stage == ATTACK && frame_level == 255) frame_stage = DECAY;
				if (edge_stage == DECAY && frame_level == sustain) frame_stage = SUSTAIN;
			end
		end
	end
	always_ff @(posedge clk) begin
		stage <= reset ? RELEASE : frame_stage;
		count <= reset ? 0 : frame_count;
		level <= reset ? 0 : frame_level;
	end
endmodule
