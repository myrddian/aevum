// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module cons32_board_sync (
	input wire cpu_clk, clk_50, reset_request, user_active, disk_active,
	output wire board_reset, user_led, disk_led
);
	// Capture even a host pulse shorter than one CPU period. Only the
	// synchronized level may reach CPU bus, input and machine logic.
	(* preserve *) logic [1:0] warm_catch = '1;
	always_ff @(posedge cpu_clk or posedge reset_request)
		if (reset_request) warm_catch <= '1;
		else warm_catch <= {warm_catch[0], 1'b0};

	(* preserve *) logic [1:0] warm_pipe = '1;
	always_ff @(posedge cpu_clk) warm_pipe <= {warm_pipe[0], warm_catch[1]};
	assign board_reset = warm_pipe[1];

	// Independent status levels. The expander consumes only stage two.
	(* preserve *) logic [1:0] led_source = 0;
	(* preserve *) logic [1:0] led_meta = 0;
	(* preserve *) logic [1:0] led_sync = 0;
	always_ff @(posedge cpu_clk) led_source <= {user_active, disk_active};
	always_ff @(posedge clk_50) begin
		led_meta <= led_source;
		led_sync <= led_meta;
	end
	assign {user_led, disk_led} = led_sync;
endmodule
