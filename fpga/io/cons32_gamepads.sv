// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Four fixed logical ports. MiSTer reports current states; the guest consumes SDL-style changes.
module cons32_gamepads (
	input logic clk, reset, accept,
	input logic [15:0] buttons[4],
	input logic [15:0] left_stick[4],
	input logic [15:0] right_stick[4],
	input logic [15:0] triggers[4],
	output logic valid,
	output logic [31:0] word
);
	logic [1:0] slot;
	logic [4:0] field;
	logic [3:0] present;
	logic [15:0] last_buttons[4];
	logic [7:0] last_axis[24];
	wire [4:0] axis_index = {1'b0,slot,2'b0} + {2'b0,slot,1'b0} + field[2:0];
	logic [7:0] axis;
	logic [4:0] sdl_button;
	wire activity = |(buttons[slot] | left_stick[slot] | right_stick[slot] | triggers[slot]);
	always_comb begin
		case (field[2:0])
			0: axis = left_stick[slot][7:0];
			1: axis = left_stick[slot][15:8];
			2: axis = right_stick[slot][7:0];
			3: axis = right_stick[slot][15:8];
			4: axis = triggers[slot][7:0];
			default: axis = triggers[slot][15:8];
		endcase
		case (field[3:0])
			0: sdl_button = 14;
			1: sdl_button = 13;
			2: sdl_button = 12;
			3: sdl_button = 11;
			4,5,6,7: sdl_button = {1'b0,field[3:0]}-4;
			8: sdl_button = 9;
			9: sdl_button = 10;
			10: sdl_button = 4;
			11: sdl_button = 6;
			12: sdl_button = 7;
			13: sdl_button = 8;
			default: sdl_button = 5;
		endcase
		valid = 0;
		word = 0;
		if (!present[slot]) begin
			valid = activity;
			word = {8'd6,2'd0,slot,19'd0,1'b1};
		end else if (field < 15) begin
			valid = buttons[slot][field[3:0]] != last_buttons[slot][field[3:0]];
			word = {8'd4,2'd0,slot,3'd0,buttons[slot][field[3:0]],11'd0,sdl_button};
		end else if (field >= 16) begin
			valid = axis != last_axis[axis_index];
			word = {8'd5,2'd0,slot,1'b0,field[2:0],axis,8'h00};
			if (field >= 20) word[15:0] = {1'b0,axis,7'd0};
		end
	end
	always_ff @(posedge clk) begin
		if (reset) begin
			slot <= 0;
			field <= 0;
			present <= 0;
			for (int n=0;n<4;n++) last_buttons[n] <= 0;
			for (int n=0;n<24;n++) last_axis[n] <= 0;
		end else if (!valid || accept) begin
			if (field == 21) begin
				field <= 0;
				slot <= slot + 1'b1;
			end else field <= field+1'b1;
			if (valid && !present[slot]) present[slot] <= 1;
			else if (field < 15) last_buttons[slot][field[3:0]] <= buttons[slot][field[3:0]];
			else if (field >= 16) last_axis[axis_index] <= axis;
		end
	end
endmodule
