// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Check the C timed-MOVE spacing rule even when a future reservation has been cancelled.
module cons32_list_spacing (
	input logic [31:0] clocks, samples, previous_target, target,
	input logic [17:0] phase,
	input logic previous_sample, next_sample,
	output logic overlap
);
	wire [31:0] old_distance = previous_target - (previous_sample ? samples : clocks);
	wire [31:0] new_distance = target - (next_sample ? samples : clocks);
	cons32_list_deadline_spacing compare (.*);
endmodule

module cons32_list_deadline_spacing (
	input logic [31:0] old_distance, new_distance,
	input logic [17:0] phase,
	input logic previous_sample, next_sample,
	output logic overlap
);
	wire signed [31:0] old_delta = $signed(old_distance);
	wire signed [31:0] new_delta = $signed(new_distance);
	wire signed [31:0] sample_delta = next_sample ? new_delta : old_delta;
	wire signed [31:0] clock_delta = next_sample ? old_delta : new_delta;
	// 160000 = 625 * 256. Move phase and the service margin to the clock
	// side, then drop its low eight bits for the exact signed integer comparison.
	wire signed [41:0] sample_units = sample_delta * 42'sd625;
	wire signed [41:0] clock_units = clock_delta * 42'sd441;
	wire signed [41:0] limit = clock_units + $signed({1'b0,phase}) +
	                           (next_sample ? 42'sd11907 : -42'sd1764);
	wire sample_first = sample_units <= (limit >>> 8);
	always_comb begin
		case ({previous_sample,next_sample})
			2'b00: overlap = 33'(old_delta) + 33'sd16 > 33'(new_delta);
			2'b11: overlap = new_delta <= old_delta;
			2'b01: overlap = sample_first;
			default: overlap = !sample_first;
		endcase
	end
endmodule
