// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns/1ps
module input_adapters_test;
	bit clk, reset=1;
	always #5 clk=!clk;
	logic [10:0] key=0;
	logic [24:0] packet=0;
	logic [15:0] buttons[4], left_stick[4], right_stick[4], triggers[4];
	wire key_valid, mouse_valid, pad_valid;
	wire [31:0] key_word, mouse_word, pad_word;
	cons32_keyboard keyboard (.clk, .reset, .key, .valid(key_valid), .word(key_word));
	cons32_mouse mouse (.clk, .reset, .accept(!key_valid), .packet, .valid(mouse_valid), .word(mouse_word));
	cons32_gamepads pads (.*, .accept(!key_valid && !mouse_valid), .valid(pad_valid), .word(pad_word));
	task automatic press(input bit down, input logic [8:0] code, input int expected, character);
		key={~key[10],down,code};
		#1;
		if (!key_valid || key_word !== (32'h01000000 | (int'(down)<<16) | expected)) $fatal(1,"key %h",key_word);
		@(negedge clk);
		if (key_valid !== (character != 0) || (key_valid && key_word !== (32'h07000000 | character)))
			$fatal(1,"character %h",key_word);
		@(negedge clk);
	endtask
	int arrivals, pushes, axes;
	always @(posedge clk) if (!reset && pad_valid && !key_valid && !mouse_valid) begin
		case (pad_word)
			32'h06200001: arrivals++;
			32'h04210000: pushes++;
			32'h0520fe00: axes++;
			default: $fatal(1,"unexpected pad event %h",pad_word);
		endcase
	end
	initial begin
		for (int i=0;i<4;i++) begin
			buttons[i]=0;
			left_stick[i]=0;
			right_stick[i]=0;
			triggers[i]=0;
		end
		repeat(2) @(negedge clk);
		reset=0;
		buttons[2]=16'h10;
		left_stick[2]=16'h00fe;
		packet={1'b1,8'hfe,8'd7,8'h21};
		press(1,9'h01c,4,97);
		if (!mouse_valid || mouse_word !== 32'h02000807) $fatal(1,"pointer motion %h",mouse_word);
		@(negedge clk);
		if (!mouse_valid || mouse_word !== 32'h03010001) $fatal(1,"pointer button %h",mouse_word);
		@(negedge clk);
		press(0,9'h01c,4,0);
		press(1,9'h058,57,0);
		press(1,9'h058,57,0);
		press(0,9'h058,57,0);
		press(1,9'h01c,4,65);
		press(1,9'h014,224,0);
		press(1,9'h021,6,3);
		press(1,9'h175,82,0);
		repeat(180) @(negedge clk);
		if (arrivals!=1 || pushes!=1 || axes!=1) $fatal(1,"pad events %d %d %d",arrivals,pushes,axes);
		$display("MiSTer input packets: keyboard/character, pointer, controller presence/button/axis passed");
		$finish;
	end
endmodule
