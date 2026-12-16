// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Classify the loaded prefix. A longer previous program can leave
// unrelated slots above last_pc. Only an adjacent producer can feed OUT.
logic [15:0] fetches, remaps, exports, forward_out;
logic [2:0] producer_rd;
logic [3:0] producer_pc;
logic producer_valid;
wire [3:0] slot_pc = ca[4:1];
wire [5:0] operation = cd[31:26];
always_ff @(posedge clk) begin
	if (reset) begin
		fetches <= 0;
		remaps <= 0;
		exports <= 0;
		forward_out <= 0;
		producer_valid <= 0;
	end else if (cfg && ca >= 32 && ca < 64) begin
		if (!ca[0])
			fetches[slot_pc] <= |cd;
		else begin
			remaps[slot_pc] <= operation == 18;
			exports[slot_pc] <= operation == 23;
			producer_valid <= operation != 0 && operation != 23 && operation != 18 &&
				(operation < 13 || operation > 16);
			producer_rd <= cd[25:23];
			producer_pc <= slot_pc;
			// Rewriting an earlier ALU invalidates a previously folded successor.
			if (slot_pc != 15) forward_out[slot_pc+1'b1] <= 0;
			forward_out[slot_pc] <= operation == 23 && producer_valid && slot_pc != 0 &&
				producer_pc == slot_pc-1'b1 && cd[22:20] == producer_rd;
		end
	end
end

wire [3:0] end_pc = in[3:0];
wire [15:0] before_end = used >> 1;
wire arithmetic = issue_fwd.op == 1 && !span && !extended_program && exports[end_pc] &&
	!(|((fetches | remaps) & used)) && !(|(exports & before_end));
wire [3:0] vector_pc = end_pc - {3'd0,forward_out[end_pc]};
wire vector_mode = state == VECTOR || (state == FREE && issue_fwd.valid && arithmetic);

// Queue band addresses in admission order. The two output registers
// break the path from scratch ready to operand and issue control.
logic [13:0] tags [0:15];
logic [3:0] head, tail_ptr;
logic [3:0] outstanding;
logic [1:0] write_part;
logic sent_last, skipped_last;
logic [50:0] output_q, spare_q;
logic held, spare, sent, skipped, completed, error_q;
wire [3:0] enables = output_q[49:46];
wire vector_space = !spare;
// Valid and all request bits come only from registers. Scratch grants
// a consecutive word on the prior write's successful completion edge.
wire vector_send = ordered && held;
wire vector_write = vector_send && |enables;
wire consume = vector_send && (enables == 0 ? !sent || local_rev.done : local_rev.ready);
wire vector_reply = skipped || (sent && local_rev.done);
wire vector_done = tex_fault || (skipped && skipped_last) ||
	(sent && local_rev.done && (sent_last || local_rev.fault));
wire vector_fault = tex_fault || sent && local_rev.done && local_rev.fault;
wire vector_push, vector_result;
wire [50:0] packed_result;

always_ff @(posedge clk) begin
	if (reset || vector_fault) begin
		head <= 0;
		tail_ptr <= 0;
		write_part <= 0;
		outstanding <= 0;
		held <= 0;
		spare <= 0;
		sent <= 0;
		skipped <= 0;
	end else begin
		if (vector_push) begin
			tags[tail_ptr] <= in[17:4];
			tail_ptr <= tail_ptr + 1'b1;
		end
		if (vector_result) begin
			write_part <= write_part == last_part ? 0 : write_part + 1'b1;
			if (write_part == last_part) head <= head + 1'b1;
		end
		if (vector_push != vector_done)
			outstanding <= vector_push ? outstanding + 1'b1 : outstanding - 1'b1;
		if (consume || !held) begin
			held <= spare || vector_result;
			output_q <= spare ? spare_q : packed_result;
			spare <= 0;
		end else if (vector_result) begin
			spare_q <= packed_result;
			spare <= 1;
		end
		if (consume || vector_reply) begin
			sent_last <= output_q[50];
			skipped_last <= output_q[50];
			sent <= consume && |enables;
			skipped <= consume && enables == 0;
		end
	end
	completed <= !reset && vector_done;
	error_q <= !reset && vector_fault;
end
