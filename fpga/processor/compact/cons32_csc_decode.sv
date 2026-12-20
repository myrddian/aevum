// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Decode the complete physical address before constructing a local word number.
module cons32_csc_decode #(parameter integer RAM_BITS=24, ROM_BITS=17) (
	input wire [31:0] a,
	input wire [3:0] lanes,
	input wire write, from_list, malformed,
	output logic [3:0] target,
	output logic [15:0] word,
	output logic [2:0] reason
);
	localparam [3:0] GFX=0, SOUND=1, DISK=2, SYS=3, RAM=4, ROM=5, LIST=6, SIZE=7, FEATURES=8, BAD=15;
	wire [15:0] lo = a[15:0];
	wire [4:0] regno = a[6:2];
	wire whole = lanes == 15;
	logic retired;
	always_comb begin
		word = {2'b0,a[15:2]};
		target = BAD;
		retired = 0;
		if ((a >> RAM_BITS) == 0) target = RAM;
		else if (a[31:17] == 15'h7fff && a[16:0] < (1 << ROM_BITS) && !write) target = ROM;
		else case (a[31:16])
			16'hf005: begin
				if (lo < 'h400) begin target=GFX; word={8'd0,a[9:2]}; end
				else if (lo >= 'h1000 && lo < 'h100c) target=SYS;
				else if (lo >= 'h2000 && lo < 'h2020 && a[3:2] != 3) target=SYS;
				else if (lo >= 'h4000 && lo < 'h4230) begin target=DISK; word={8'd0,a[9:2]}; end
				else if (lo >= 'h6000 && lo < 'h600c) target=SYS;
				else if (lo >= 'h7000 && lo < 'h82c0) target=SYS;
				else if (lo >= 'ha000 && lo < 'ha00c) target=SYS;
				else if (lo[15:12] == 'hb) begin target=SOUND; word={6'd0,a[11:2]}; end
				else if (lo == 'hd000) target=SIZE;
				else if (lo == 'he018) target=FEATURES;
				else if (lo[15:8]=='he1 && !from_list &&
					(regno<=3 || regno==9 || regno==10 || (regno>=12 && regno<=16))) target=LIST;
				else if (lo=='hc010) begin target=GFX; word={3'd2,13'd0}; end
				else if (lo=='hc09c || lo=='hc0a0) begin target=GFX; word={3'd4,12'd0,lo=='hc0a0}; end
				else if (lo=='hc008 || lo=='hc0b0 || (lo>='hc300 && lo<='hc354 && lo!='hc338)
					|| (lo>='hc360 && lo<='hc38c)) begin target=GFX; word={3'd1,3'd0,a[11:2]}; end
				else retired=(lo>='h9000 && lo<'ha000) || (lo>='hc080 && lo<'hc090)
					|| (lo>='hc0f0 && lo<'hc0f8) || (lo>='hc200 && lo<'hc2fc)
					|| (lo>='he800 && lo<'hed20);
			end
			16'hf025: begin
				if (lo>='h8000 && lo<'hc000) begin target=GFX; word={3'd3,1'b0,a[13:2]}; end
				else retired=(lo>='h2000 && lo<'h2400) || (lo>='h4000 && lo<'h8000);
			end
			16'hf026: if (lo<'h5000) begin target=GFX; word={3'd5,a[14:2]}; end
			16'hf027: begin target=GFX; word={3'd6,13'd0}; end
			16'hf02a: retired=lo<'hc000;
			16'hf02b: retired=lo<'h8000;
			default: ;
		endcase
	end
	always_comb begin
		reason=0;
		if (!malformed && a[1:0]==0 && lanes!=0) begin
			if (retired) reason=a[31:16]=='hf005 && lo>='he800 ? 6 : 1;
			else if (!whole && (target==LIST || target==SOUND || target==SIZE || target==FEATURES ||
				(target==SYS && !(lo>='h7000 && lo<'h82c0)) || (target==DISK && a[9]))) reason=2;
			else if (write && (target==SIZE || target==FEATURES)) reason=1;
		end
	end
endmodule
