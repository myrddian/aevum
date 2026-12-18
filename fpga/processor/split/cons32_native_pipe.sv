// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Architectural slot numbers grow from the bottom of the private file.
// Only commit changes the backing file. No operand or tag goes to the CSC.
module cons32_native_pipe (
	input wire clk, reset, hold, first,
	input wire [7:0] ir,
	input wire [31:0] operand,
	input wire [6:0] live,
	input wire [31:0] tos, nos,
	output wire busy, issued, commit, pending,
	output wire [1:0] operation,
	output wire [31:0] value
);
	logic [4:0] code;
	always_comb case (ir)
		8'h01: code=1;  // LIT
		8'h02: code=0;  // DUP
		8'h05: code=2;
		8'h06: code=3;
		8'h07: code=4;
		8'h08: code=5;
		8'h09: code=6;
		8'h0a: code=20;
		8'h0b: code=21;
		8'h1e: code=8;
		8'h1f: code=9;
		8'h20: code=10;
		8'h21: code=11;
		8'h22: code=16;
		8'h23: code=17;
		8'h24: code=18;
		8'h25: code=19;
		8'h27: code=7;
		8'h28: code=22;
		8'h29: code=23;
		8'h2a: code=24;
		8'h4d: code=14;
		8'h4e: code=15;
		default: code=31;
	endcase

	logic [6:0] reserved;
	wire empty, ready, valid;
	wire [5:0] result_slot;
	wire [6:0] depth=empty ? live : reserved;
	wire push=code==0 || code==1;
	wire unary=code==7 || code==0;
	wire divide=code[4:2]==4;
	wire product=code==11 || code==14 || code==15;
	wire depth_ok=(code==1 || depth>=(unary ? 1 : 2)) && (!push || depth<64);
	// Zero and underflow use the normal microcode vectors. Recheck a
	// divisor after older producers have retired, before reserving a tag.
	wire eligible=first && code!=31 && depth_ok && (!divide || (empty && tos!=0));
	wire launch=eligible && !hold;
	wire [5:0] top=depth[5:0]-6'd1;
	wire [5:0] lower=depth[5:0]-6'd2;
	wire [5:0] dst=push ? depth[5:0] : unary ? top : lower;
	assign issued=launch && ready;
	assign busy=!empty || eligible;
	assign pending=!empty || (issued && (divide || product));
	assign commit=valid && !hold;
	assign operation=result_slot==live[5:0] ? 2'd1 :
		result_slot==live[5:0]-6'd2 ? 2'd2 : 2'd0;
	always_ff @(posedge clk) begin
		if (reset) reserved<=0;
		else if (issued) reserved<={1'b0,dst}+7'd1;
	end

	cons32_split_exec #(.NATIVE(1)) execution (
		.clk,.reset,.flush(1'b0),.live,.tos,.nos,
		.in_valid(launch),.in_ready(ready),.op(code),.lhs(unary ? top : lower),
		.rhs(top),.dst,.imm(operand),.out_ready(!hold),.out_valid(valid),
		.out_dst(result_slot),.out_value(value),.out_flags(),.out_fault(),.empty);
endmodule
