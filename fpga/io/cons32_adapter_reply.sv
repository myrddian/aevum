// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Writes the data of INQUIRY, REQUEST SENSE or READ CAPACITY into the sector buffer from offset 0,
// one word per edge after the command tick, and only the first count bytes. The adapter stays
// busy meanwhile, so the guest cannot reach the buffer until the last word is in.
module cons32_adapter_reply (
	input logic clk, reset, advance, start,
	input logic [1:0] kind,
	input logic [5:0] count,
	// The sense as {ASC, key}, or the last LBA, held by the adapter until done.
	input logic [31:0] value,
	output wire done, write,
	output wire [6:0] addr,
	output wire [3:0] lanes,
	output logic [31:0] word
);
	localparam [1:0] INQUIRY_DATA=0, SENSE_DATA=1;
	logic running;
	logic [1:0] held_kind;
	logic [5:0] held_count;
	logic [3:0] index;
	wire [5:0] base = {index,2'b0};
	assign write = running && advance;
	assign done = write && base + 6'd4 >= held_count;
	assign addr = {3'd0,index};
	genvar b;
	generate for (b=0; b<4; b=b+1) begin : enables
		assign lanes[b] = base + b < held_count;
	end endgenerate
	always_ff @(posedge clk) begin
		if (reset || done) running <= 0;
		else if (start) running <= 1;
		if (start) begin
			held_kind <= kind;
			held_count <= count;
			index <= 0;
		end else if (write) index <= index + 1'b1;
	end
	// Bytes are little-endian within a word: byte 4n is bits 7-0 of word n.
	always_comb begin
		word = 0;
		if (held_kind == INQUIRY_DATA) case (index)
			0: word = 32'h02028000;
			1: word = 32'h0000001f;
			2: word = 32'h534e4f43; // "CONS"
			3: word = 32'h2032332d; // "-32 "
			4: word = 32'h4b534944; // "DISK"
			5, 6, 7: word = 32'h20202020;
			8: word = 32'h35313030; // "0015"
			default: ;
		endcase else if (held_kind == SENSE_DATA) case (index)
			0: word = {12'd0,value[3:0],16'h0070};
			1: word = 32'h0a000000;
			3: word = {24'd0,value[11:4]};
			default: ;
		endcase else
			word = index == 0 ? {value[7:0],value[15:8],value[23:16],value[31:24]} : 32'h00020000;
	end
endmodule
