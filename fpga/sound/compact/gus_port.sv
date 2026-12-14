// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// One transaction in flight. Bundled addresses and data stay stable until acknowledgement.
// Both clocks must see reset together, including on warm reset.
module gus_port (
	input logic clk, clk_mem, reset, guest_edge,
	input logic valid, store,
	input logic [15:0] word_addr,
	input logic [31:0] wdata,
	output wire done,
	output logic [31:0] q,
	output wire aux_valid, aux_write,
	output wire [18:0] aux_word,
	output wire [31:0] aux_data,
	input logic aux_accept, aux_reply, aux_other,
	input logic [31:0] aux_q
);
	logic sent, outstanding, complete;
	logic ack_a, ack_b, req_a, req_b;
	logic [31:0] response;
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
			// Data settles before the second acknowledgement stage is visible.
			q <= response;
			if (done) outstanding <= 0;
			else if (valid && !outstanding) begin
				sent <= !sent;
				outstanding <= 1;
			end
		end
	end

	// Offer the final read only in phase 5. The current SDRAM controller
	// issues a single word then, avoiding a speculative read outside the bank.
	logic [4:0] slots;
	logic reading;
	assign aux_valid = !reset && req_b != complete && !reading &&
	                   (store || !(&word_addr) || slots[4]);
	assign aux_word = {3'b0,word_addr};
	assign aux_data = wdata;
	assign aux_write = store;
	always_ff @(posedge clk_mem) begin
		slots <= {slots[3:0],guest_edge};
		if (reset) begin
			req_a <= 0;
			req_b <= 0;
			complete <= 0;
			reading <= 0;
		end else begin
			req_a <= sent;
			req_b <= req_a;
			if (aux_accept) begin
				if (store) complete <= req_b;
				else reading <= 1;
			end
			if (reading && aux_reply && !aux_other) begin
				response <= aux_q;
				reading <= 0;
				complete <= req_b;
			end
		end
	end
endmodule
