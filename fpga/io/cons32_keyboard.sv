// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// MiSTer set-2 make/break packets to guest SDL scancodes and US-layout character events.
module cons32_keyboard (
	input logic clk, reset,
	input logic [10:0] key,
	output wire valid,
	output wire [31:0] word
);
	logic toggle, caps, num_lock, caps_down, num_down;
	logic [1:0] shift, ctrl, alt;
	logic [7:0] trailing;
	logic [7:0] usage, character;
	wire packet = key[10] != toggle;
	wire pressed = key[9];
	wire shifted = |shift;
	logic [7:0] basic_usage, extended_usage;
	assign usage = key[8] ? extended_usage : basic_usage;
	always_comb begin
		case (key[8:0])
			9'h001: basic_usage = 8'd66;
			9'h003: basic_usage = 8'd62;
			9'h004: basic_usage = 8'd60;
			9'h005: basic_usage = 8'd58;
			9'h006: basic_usage = 8'd59;
			9'h007: basic_usage = 8'd69;
			9'h009: basic_usage = 8'd67;
			9'h00a: basic_usage = 8'd65;
			9'h00b: basic_usage = 8'd63;
			9'h00c: basic_usage = 8'd61;
			9'h00d: basic_usage = 8'd43;
			9'h00e: basic_usage = 8'd53;
			9'h011: basic_usage = 8'd226;
			9'h012: basic_usage = 8'd225;
			9'h014: basic_usage = 8'd224;
			9'h015: basic_usage = 8'd20;
			9'h016: basic_usage = 8'd30;
			9'h01a: basic_usage = 8'd29;
			9'h01b: basic_usage = 8'd22;
			9'h01c: basic_usage = 8'd4;
			9'h01d: basic_usage = 8'd26;
			9'h01e: basic_usage = 8'd31;
			9'h021: basic_usage = 8'd6;
			9'h022: basic_usage = 8'd27;
			9'h023: basic_usage = 8'd7;
			9'h024: basic_usage = 8'd8;
			9'h025: basic_usage = 8'd33;
			9'h026: basic_usage = 8'd32;
			9'h029: basic_usage = 8'd44;
			9'h02a: basic_usage = 8'd25;
			9'h02b: basic_usage = 8'd9;
			9'h02c: basic_usage = 8'd23;
			9'h02d: basic_usage = 8'd21;
			9'h02e: basic_usage = 8'd34;
			9'h031: basic_usage = 8'd17;
			9'h032: basic_usage = 8'd5;
			9'h033: basic_usage = 8'd11;
			9'h034: basic_usage = 8'd10;
			9'h035: basic_usage = 8'd28;
			9'h036: basic_usage = 8'd35;
			9'h03a: basic_usage = 8'd16;
			9'h03b: basic_usage = 8'd13;
			9'h03c: basic_usage = 8'd24;
			9'h03d: basic_usage = 8'd36;
			9'h03e: basic_usage = 8'd37;
			9'h041: basic_usage = 8'd54;
			9'h042: basic_usage = 8'd14;
			9'h043: basic_usage = 8'd12;
			9'h044: basic_usage = 8'd18;
			9'h045: basic_usage = 8'd39;
			9'h046: basic_usage = 8'd38;
			9'h049: basic_usage = 8'd55;
			9'h04a: basic_usage = 8'd56;
			9'h04b: basic_usage = 8'd15;
			9'h04c: basic_usage = 8'd51;
			9'h04d: basic_usage = 8'd19;
			9'h04e: basic_usage = 8'd45;
			9'h052: basic_usage = 8'd52;
			9'h054: basic_usage = 8'd47;
			9'h055: basic_usage = 8'd46;
			9'h058: basic_usage = 8'd57;
			9'h059: basic_usage = 8'd229;
			9'h05a: basic_usage = 8'd40;
			9'h05b: basic_usage = 8'd48;
			9'h05d: basic_usage = 8'd49;
			9'h061: basic_usage = 8'd100;
			9'h066: basic_usage = 8'd42;
			9'h069: basic_usage = 8'd89;
			9'h06b: basic_usage = 8'd92;
			9'h06c: basic_usage = 8'd95;
			9'h070: basic_usage = 8'd98;
			9'h071: basic_usage = 8'd99;
			9'h072: basic_usage = 8'd90;
			9'h073: basic_usage = 8'd93;
			9'h074: basic_usage = 8'd94;
			9'h075: basic_usage = 8'd96;
			9'h076: basic_usage = 8'd41;
			9'h077: basic_usage = 8'd83;
			9'h078: basic_usage = 8'd68;
			9'h079: basic_usage = 8'd87;
			9'h07a: basic_usage = 8'd91;
			9'h07b: basic_usage = 8'd86;
			9'h07c: basic_usage = 8'd85;
			9'h07d: basic_usage = 8'd97;
			9'h07e: basic_usage = 8'd71;
			9'h083: basic_usage = 8'd64;
			default: basic_usage = 0;
		endcase
	end
	always_comb begin
		case (key[8:0])
			9'h111: extended_usage = 8'd230;
			9'h114: extended_usage = 8'd228;
			9'h11f: extended_usage = 8'd227;
			9'h127: extended_usage = 8'd231;
			9'h12f: extended_usage = 8'd101;
			9'h14a: extended_usage = 8'd84;
			9'h15a: extended_usage = 8'd88;
			9'h169: extended_usage = 8'd77;
			9'h16b: extended_usage = 8'd80;
			9'h16c: extended_usage = 8'd74;
			9'h170: extended_usage = 8'd73;
			9'h171: extended_usage = 8'd76;
			9'h172: extended_usage = 8'd81;
			9'h174: extended_usage = 8'd79;
			9'h175: extended_usage = 8'd82;
			9'h177: extended_usage = 8'd72;
			9'h17a: extended_usage = 8'd78;
			9'h17c: extended_usage = 8'd70;
			9'h17d: extended_usage = 8'd75;
			default: extended_usage = 0;
		endcase
	end
	always_comb begin
		case (usage)
			8'd30: character = shifted ? 8'd33 : 8'd49;
			8'd31: character = shifted ? 8'd64 : 8'd50;
			8'd32: character = shifted ? 8'd35 : 8'd51;
			8'd33: character = shifted ? 8'd36 : 8'd52;
			8'd34: character = shifted ? 8'd37 : 8'd53;
			8'd35: character = shifted ? 8'd94 : 8'd54;
			8'd36: character = shifted ? 8'd38 : 8'd55;
			8'd37: character = shifted ? 8'd42 : 8'd56;
			8'd38: character = shifted ? 8'd40 : 8'd57;
			8'd39: character = shifted ? 8'd41 : 8'd48;
			8'd40: character = 8'd10;
			8'd42: character = 8'd8;
			8'd43: character = 8'd9;
			8'd44: character = 8'd32;
			8'd45: character = shifted ? 8'd95 : 8'd45;
			8'd46: character = shifted ? 8'd43 : 8'd61;
			8'd47: character = shifted ? 8'd123 : 8'd91;
			8'd48: character = shifted ? 8'd125 : 8'd93;
			8'd49: character = shifted ? 8'd124 : 8'd92;
			8'd51: character = shifted ? 8'd58 : 8'd59;
			8'd52: character = shifted ? 8'd34 : 8'd39;
			8'd53: character = shifted ? 8'd126 : 8'd96;
			8'd54: character = shifted ? 8'd60 : 8'd44;
			8'd55: character = shifted ? 8'd62 : 8'd46;
			8'd56: character = shifted ? 8'd63 : 8'd47;
			8'd84: character = 8'd47;
			8'd85: character = 8'd42;
			8'd86: character = 8'd45;
			8'd87: character = 8'd43;
			8'd88: character = 8'd10;
			default: begin
				character = 0;
				if (usage >= 4 && usage <= 29) character = (shifted ^ caps ? 8'd65 : 8'd97) + usage - 8'd4;
				if (num_lock && usage >= 89 && usage <= 97) character = usage - 8'd40;
				if (num_lock && usage == 98) character = 48;
				if (num_lock && usage == 99) character = 46;
			end
		endcase
		if (|ctrl) character = usage == 6 ? 3 : 0;
		if (|alt || !pressed) character = 0;
	end
	assign valid = (packet && usage != 0) || trailing != 0;
	assign word = packet ? {8'd1,7'd0,pressed,8'd0,usage} : {8'd7,16'd0,trailing};
	always_ff @(posedge clk) begin
		toggle <= key[10];
		trailing <= !reset && packet ? character : 0;
		if (reset) begin
			shift <= 0;
			ctrl <= 0;
			alt <= 0;
			caps <= 0;
			num_lock <= 0;
			caps_down <= 0;
			num_down <= 0;
		end else if (packet) begin
			case (usage)
				224,228: ctrl[usage[2]] <= pressed;
				225,229: shift[usage[2]] <= pressed;
				226,230: alt[usage[2]] <= pressed;
				57: begin
					if (pressed && !caps_down) caps <= !caps;
					caps_down <= pressed;
				end
				83: begin
					if (pressed && !num_down) num_lock <= !num_lock;
					num_down <= pressed;
				end
				default: ;
			endcase
		end
	end
endmodule
