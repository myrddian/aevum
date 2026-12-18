// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns/1ps
module bank_test #(parameter integer WIDTH=44, BITS=9);
	reg clk=0, write=0;
	reg [BITS-1:0] lookup=0, dest=0;
	reg [WIDTH-1:0] data=0;
	wire [WIDTH-1:0] q;
	reg [WIDTH-1:0] reference[0:(1<<BITS)-1];
	cons32_cache_bank #(.WIDTH(WIDTH),.BITS(BITS)) dut(.*);
	always #15 clk=!clk;
	initial begin
		repeat(3) @(negedge clk);
		for(integer t=0;t<4096;t=t+1) begin
			#2;
			write=t<(1<<BITS) || (t%3)!=0;
			dest=t<(1<<BITS) ? t : $random;
			lookup=t<(1<<BITS) || t%2==0 ? dest : $random;
			data={$random,$random};
			@(posedge clk);
			if (write) reference[dest]=data;
			@(negedge clk);
			#2;
			if (q!==reference[lookup]) $fatal(1,"t=%d lookup=%h got=%h want=%h",t,lookup,q,reference[lookup]);
		end
		$display("PASS cache bank width=%d bits=%d 4096 cycles",WIDTH,BITS);
		$finish;
	end
endmodule
