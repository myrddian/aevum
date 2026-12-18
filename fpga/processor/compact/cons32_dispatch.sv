// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_dispatch #(parameter bit PIPELINE=0) (
	input logic clk, clear, executing, indexed_op, we,
	input logic [9:0] write_index,
	input logic [12:0] write_entry,
	input logic [7:0] opcode,
	input logic [12:0] index_sum,
	output wire [11:0] target,
	output wire [9:0] index_used,
	output wire native_missing, indexed_missing, overflow, table_wait
);
	(* ramstyle = "M10K, no_rw_check" *) logic [12:0] dispatch_store [0:1023];
	initial for (int i=0; i<1024; i++) dispatch_store[i]=13'd4096;
	always_ff @(posedge clk) if (we) dispatch_store[write_index]<=write_entry;

	wire [9:0] read_index=indexed_op ? index_used : {2'b0,opcode};
	logic [12:0] lookup;
	always_ff @(negedge clk) lookup<=dispatch_store[read_index];

	generate if (PIPELINE) begin : staged
		// The native fault check runs from opcode predecode in parallel with
		// target lookup. Programming is permitted only while execution is stopped.
		(* ramstyle = "MLAB, no_rw_check" *) logic missing [0:255];
		initial for (int i=0; i<256; i++) missing[i]=1;
		always_ff @(posedge clk) if (we && write_index[9:8]==0) missing[write_index[7:0]]<=write_entry[12];
		assign native_missing=missing[opcode];

		// Freeze the index and its bounds check, then capture the complete
		// response before allowing any architectural effects of DISPATCH.
		logic have_index, have_result, out_of_range;
		logic [9:0] index_q;
		logic [12:0] result_q;
		always_ff @(posedge clk) begin
			if (clear) begin
				have_index<=0;
				have_result<=0;
			end else if (executing && indexed_op) begin
				if (!have_index) begin
					index_q<=index_sum[9:0];
					out_of_range<=|index_sum[12:10];
					have_index<=1;
				end else if (!have_result) begin
					result_q<=lookup;
					have_result<=1;
				end
			end
		end
		assign index_used=index_q;
		assign overflow=out_of_range;
		assign table_wait=indexed_op && !have_result;
		assign indexed_missing=result_q[12];
		assign target=indexed_op ? result_q[11:0] : lookup[11:0];
	end else begin : legacy
		assign index_used=index_sum[9:0];
		assign overflow=|index_sum[12:10];
		assign table_wait=0;
		assign native_missing=lookup[12];
		assign indexed_missing=lookup[12];
		assign target=lookup[11:0];
	end endgenerate
endmodule
