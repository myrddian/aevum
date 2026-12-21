// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module vr_fabric (
	`include "fabric_ports.svh"
);
	typedef enum logic [1:0] {PICK, OFFER, STREAM, WAIT_REPLY} state_t;
	state_t state;
	localparam logic [1:0] VIDEO=0, FILL=1, BLIT=2, DRAIN=3;
	logic [1:0] turn, owner, pick;
	logic [3:0] count;
	logic write, local_write;
	// A single local enable cancels all offers and replies on reset.
	// The four clients clear their own state on the next clock. Their
	// request bits can therefore feed the priority encoder directly.
	logic armed;
	always_ff @(posedge clk or posedge reset)
		if (reset) armed <= 0;
		else armed <= 1;
	wire [3:0] valid = {draining_fwd.valid, transfer_fwd.valid, fill_fwd.valid, video_fwd.valid};
	always_comb begin
		pick = turn;
		for (int k=3; k>=0; k=k-1)
			if (valid[turn+k[1:0]]) pick = turn+k[1:0];
	end
	wire [1:0] grant = state == PICK ? pick : owner;
	wire [3:0] tag = 4'b1 << grant;
	wire is_drain = grant == DRAIN;
	wire is_word = grant[1];
	wire [20:0] index = is_drain ? draining_fwd.word_index[21:1] : transfer_fwd.beat_index;
	wire [63:0] payload = is_drain ? {2{draining_fwd.data}} : transfer_fwd.data;
	wire [7:0] enables = is_drain ? (draining_fwd.word_index[0] ? 8'hf0 : 8'h0f) : transfer_fwd.be;
	wire is_write = is_word ? |enables : grant == VIDEO && |video_fwd.area;
	wire [16:0] line_index = grant == VIDEO ? video_fwd.line_addr :
							 grant == FILL ? fill_fwd.line_addr : index[20:4];
	wire request = armed && state != WAIT_REPLY && valid[grant];
	wire check = request && is_word && is_write;
	wire blocked = check && !protection_rev.allow;
	assign protection_fwd.check = check;
	assign protection_fwd.beat_index = index;
	assign protection_fwd.halves = {|enables[7:4],|enables[3:0]};
	assign backend_fwd.send = request && !blocked;
	assign backend_fwd.area = grant == VIDEO ? video_fwd.area : 2'd0;
	assign backend_fwd.write = is_write;
	assign backend_fwd.base = is_word && is_write ? index : {line_index,4'b0};
	assign backend_fwd.data = is_word ? payload : video_fwd.data;
	assign backend_fwd.mask = is_word && is_write ? enables : 8'hff;
	wire accepted = backend_fwd.send && backend_rev.ready;
	wire [3:0] take = accepted ? tag : 4'd0;
	wire replying = armed && state == WAIT_REPLY;
	wire error = replying && backend_rev.error;
	wire beat = replying && !write && backend_rev.beat && !error;
	wire written = replying && write && backend_rev.written && !error;
	wire finish = error || written || (beat && count == 15);
	wire [3:0] give = beat ? tag : 4'd0;
	wire [3:0] last = finish ? tag : 4'd0;
	wire [3:0] fault = error ? tag : 4'd0;
	assign video_rev = {take[VIDEO],give[VIDEO],last[VIDEO],fault[VIDEO]};
	assign fill_rev = {take[FILL],give[FILL],last[FILL],fault[FILL]};
	assign transfer_rev = {take[BLIT],give[BLIT],last[BLIT],fault[BLIT]};
	assign draining_rev_take = take[DRAIN];
	assign draining_rev_visible = written && grant == DRAIN;
	assign draining_rev_fault = fault[DRAIN];
	assign read_data_fwd.data = backend_rev.data;
	logic [16:0] written_sector;
	assign cache_fwd = {written && local_write,written_sector};
	always_ff @(posedge clk) begin
		if (reset) begin
			state <= PICK;
			turn <= 0;
			owner <= 0;
			count <= 0;
			write <= 0;
			local_write <= 0;
		end else case (state)
			PICK,OFFER: if (blocked) begin
				state <= PICK;
				turn <= grant + 1'b1;
			end else if (request) begin
				owner <= grant;
				state <= OFFER;
				if (accepted) begin
					write <= is_write;
					written_sector <= index[20:4];
					local_write <= is_word && is_write;
					count <= 0;
					if (grant == VIDEO && is_write) begin
						state <= STREAM;
						count <= 1;
					end else state <= WAIT_REPLY;
				end
			end else state <= PICK; // A reset client withdrew its offer.
			STREAM: if (accepted) begin
				count <= count+1'b1;
				if (count == 15) state <= WAIT_REPLY;
			end
			WAIT_REPLY: begin
				if (beat) count <= count+1'b1;
				if (finish) begin
					turn <= owner+1'b1;
					state <= PICK;
				end
			end
			default: state <= PICK;
		endcase
	end
endmodule
