// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// One transaction in flight. Bundled addresses and data stay stable until acknowledgement.
// Hold the payload through acknowledgement. Reset the memory side locally.
module gus_port (
	input logic clk, clk_mem, reset,
	input logic valid, store,
	input logic [15:0] word_addr,
	input logic [31:0] wdata,
	output wire done,
	output logic [31:0] q,
	output wire aux_valid, aux_write,
	output wire [15:0] aux_word,
	output wire [31:0] aux_data,
	input logic aux_accept, aux_reply,
	input logic [31:0] aux_q
);
	logic sent, outstanding, complete;
	logic ack_a, ack_b, req_a, req_b;
	logic [31:0] response;
	logic [1:0] reset_pipe = '1;
	logic [15:0] address;
	logic [31:0] payload;
	logic writing;
	assign done = outstanding && ack_b == sent;
	always_ff @(posedge clk) begin
		if (reset) begin
			ack_a <= 0;
			ack_b <= 0;
			sent <= 0;
			outstanding <= 0;
		end else begin
			ack_a <= complete;
			ack_b <= ack_a;
			if (outstanding && ack_a != ack_b) q <= response;
			if (done) outstanding <= 0;
			else if (valid && !outstanding) begin
				address <= word_addr;
				payload <= wdata;
				writing <= store;
				sent <= !sent;
				outstanding <= 1;
			end
		end
	end

	logic reading;
	assign aux_valid = !reset_pipe[1] && req_b != complete && !reading;
	assign aux_word = address;
	assign aux_data = payload;
	assign aux_write = writing;
	always_ff @(posedge clk_mem) begin
		reset_pipe <= {reset_pipe[0],reset};
		if (reset_pipe[1]) begin
			req_a <= 0;
			req_b <= 0;
			complete <= 0;
			reading <= 0;
		end else begin
			req_a <= sent;
			req_b <= req_a;
			if (aux_accept) begin
				if (writing) complete <= req_b;
				else reading <= 1;
			end
			if (reading && aux_reply) begin
				response <= aux_q;
				reading <= 0;
				complete <= req_b;
			end
		end
	end
endmodule
