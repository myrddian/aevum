// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// All storage transactions use reserved XS-DS addresses. Guest READY never depends on a fill.
module cons32_sound_memory (
	input logic clk_mem, cold, guest_edge, seek, ram_wr, ram_rd, frame,
	input logic [18:0] cursor,
	input logic [31:0] data,
	input logic [20:0] point [8],
	input logic [7:0] playing, wide,
	output logic [31:0] ram_q,
	output logic [15:0] samples [8],
	output wire samples_ready,
	output logic aux_valid, aux_write,
	output logic aux_urgent,
	output logic [18:0] aux_word,
	output logic [31:0] aux_data,
	input logic aux_accept, aux_reply, aux_other,
	input logic [31:0] aux_q
);
	localparam HOST=0, STORE=1, SAMPLE=2;
	logic [1:0] kind, outstanding;
	logic [18:0] issued, cached_addr[8];
	logic [31:0] cached_data[8];
	logic [7:0] valid;
	function automatic logic hit(input logic [18:0] word_addr);
		return valid[word_addr[2:0]] && cached_addr[word_addr[2:0]] == word_addr;
	endfunction

	localparam QUEUE_BITS = 5;
	localparam DEPTH = 1 << QUEUE_BITS;
	logic [QUEUE_BITS:0] head, tail, fence;
	logic [18:0] writes_addr[DEPTH];
	logic [31:0] writes_data[DEPTH];
	wire [QUEUE_BITS-1:0] rd_slot = head[QUEUE_BITS-1:0], wr_slot = tail[QUEUE_BITS-1:0];
	wire push = guest_edge && ram_wr;
	wire pop = aux_accept && kind == STORE;
	logic render;
	logic [3:0] lane;
	logic [20:0] frame_point[8];
	logic [7:0] active, word_format;
	wire [2:0] lane_id = lane[2:0];
	wire reading_point = render && head == fence && !lane[3];
	wire [18:0] wanted = seek ? data[20:2] : cursor;
	wire [18:0] following = wanted + 19'd1;
	wire [18:0] ahead = wanted + 19'd2;
	assign samples_ready = !render;
	wire [18:0] returned = issued + {18'd0,aux_other};
	wire host_reply = aux_reply && outstanding == HOST;
	wire point_reply = aux_reply && outstanding == SAMPLE && !aux_other;

	// A store is visible on its guest edge, even while frame reads hold it in the ordered queue.
	// Prefer the youngest pending store, including when the circular queue wraps.
	logic [DEPTH-1:0] pending;
	logic [QUEUE_BITS-1:0] last_match, before_tail;
	logic recent, wrapped_match;
	always_comb begin
		recent = 0;
		wrapped_match = 0;
		last_match = 0;
		before_tail = 0;
		for (int i=0; i<DEPTH; i++) begin
			if (pending[i] && writes_addr[i] == cursor) begin
				recent = 1;
				last_match = QUEUE_BITS'(i);
				if (QUEUE_BITS'(i) < wr_slot) begin
					wrapped_match = 1;
					before_tail = QUEUE_BITS'(i);
				end
			end
		end
	end
	always_comb begin
		ram_q = cached_data[cursor[2:0]];
		if (host_reply && returned == cursor) ram_q = aux_q;
		if (recent) ram_q = writes_data[wrapped_match ? before_tail : last_match];
	end
	always_comb begin
		aux_urgent = ((seek || ram_rd) && !hit(wanted)) || (ram_rd && !hit(following));
		kind = HOST;
		aux_word = wanted;
		aux_valid = 1;
		aux_data = writes_data[rd_slot];
		if ((seek || ram_rd) && !hit(wanted)) aux_word = wanted;
		else if (ram_rd && !hit(following)) aux_word = following;
		else if (head != tail && (!render || head != fence)) begin
			kind = STORE;
			aux_word = writes_addr[rd_slot];
		end else if (reading_point && active[lane_id]) begin
			kind = SAMPLE;
			aux_word = frame_point[lane_id][20:2];
		end else if (!hit(wanted)) aux_word = wanted;
		else if (!hit(following)) aux_word = following;
		else if (!hit(ahead)) aux_word = ahead;
		else aux_valid = 0;
		aux_write = kind == STORE;
	end
	always_ff @(posedge clk_mem) begin
		if (cold) begin
			head <= 0;
			tail <= 0;
			valid <= 0;
			pending <= 0;
		end else begin
			if (push) begin
				writes_addr[wr_slot] <= cursor;
				writes_data[wr_slot] <= data;
				tail <= tail + 1'b1;
				pending[wr_slot] <= 1;
			end
			if (pop) begin
				head <= head + 1'b1;
				if (!push || wr_slot != rd_slot) pending[rd_slot] <= 0;
				if (hit(aux_word)) cached_data[aux_word[2:0]] <= aux_data;
			end
			if (aux_accept) begin
				outstanding <= kind;
				issued <= aux_word;
			end
			if (host_reply) begin
				valid[returned[2:0]] <= 1;
				cached_addr[returned[2:0]] <= returned;
				cached_data[returned[2:0]] <= aux_q;
			end
		end
	end
	always_ff @(posedge clk_mem) begin
		if (cold) begin
			render <= 0;
			lane <= 0;
		end else if (guest_edge && frame) begin
			for (int i=0; i<8; i++) frame_point[i] <= point[i];
			active <= playing;
			word_format <= wide;
			fence <= tail + {{QUEUE_BITS{1'b0}},push};
			lane <= 0;
			render <= 1;
		end else if (reading_point && (!active[lane_id] || point_reply)) begin
			if (!active[lane_id]) samples[lane_id] <= 0;
			else if (word_format[lane_id])
				samples[lane_id] <= frame_point[lane_id][1] ? aux_q[31:16] : aux_q[15:0];
			else samples[lane_id] <= {aux_q[8*frame_point[lane_id][1:0] +: 8],8'd0};
			lane <= lane + 1'b1;
			if (lane == 7) render <= 0;
		end
	end
	// synthesis translate_off
	always @(posedge clk_mem) if (!cold) begin
		if (guest_edge && ram_rd && !recent && !hit(cursor) && !(host_reply && returned == cursor))
			$fatal(1,"sound SRAM_DATA missed its C edge at word %h",cursor);
		if (push && tail == (head ^ (QUEUE_BITS+1)'(DEPTH)) && !pop) $fatal(1,"sound write queue exhausted");
		if (guest_edge && frame && render) $fatal(1,"sound sample fetch missed its frame");
	end
	// synthesis translate_on
endmodule
