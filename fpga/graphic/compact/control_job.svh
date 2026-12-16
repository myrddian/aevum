// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Reuse the single descriptor walker without swapping out the replay bank.
// Validate the current display pair before allowing any numerical export.
logic [23:0] result_base, result_stride;
logic [12:0] result_width;
logic [24:0] result_size;
wire [31:0] current_a = active.valid ? {8'd0,active.r0} : 32'd0;
wire [31:0] current_b = active.valid ? {8'd0,active.r1} : 32'hc0000;
wire job_pages = candidate.valid && !candidate.flip &&
	candidate.r0 == current_a && candidate.r1 == current_b;
wire job_judged = tick && job_status == 1 && !job_executing && !job_stop &&
	(event_end || verdict_wait);
wire job_reject = job_judged && (|outcome[3:0] || !job_pages);
wire job_launch = job_judged && !job_reject;
wire job_done = tick && job_executing && dispatch_rev.complete;
wire job_failed = validation_fwd.event_kind == 0 && ev[31];
wire dl_begin = action && off == 'h384;
wire dl_pop = accept && target == CTRL && !wr && off == 'h38c;
wire dl_invalid = d != job_token || !d || !dl_length ||
	{1'b0,dl_first}+{1'b0,dl_length} > {8'd0,result_size};
assign job_refusal =
	wr && off=='h374 && d==1 && (frozen || run || saved || |us) ? 4 :
	wr && off=='h384 && (job_status!=2 || dl_remaining!=0 || download_busy) ? 4 :
	wr && off=='h384 && dl_invalid ? 3 :
	!wr && off=='h38c && dl_level==0 ? 4 : 0;

always_ff @(posedge clk) begin
	if (reset) begin
		job_status <= 0;
		job_token <= 0;
		job_error <= 0;
		job_executing <= 0;
		job_cancel <= 0;
		has_result <= 0;
	end else if (job_start) begin
		job_token <= &job_token ? 32'd1 : job_token + 1'b1;
		job_status <= 1;
		job_cancel <= 0;
		job_error <= 0;
		has_result <= 0;
	end else if (job_done) begin
		job_executing <= 0;
		if (job_stop || job_cancel)
			job_status <= 0;
		else if (job_failed || !has_result) begin
			job_status <= 3;
			job_error <= job_failed ? {6'd0,ev[25:0]} : 32'd9;
		end else
			job_status <= 2;
	end else if (job_stop) begin
		job_cancel <= job_executing;
		if (!job_executing) job_status <= 0;
		job_error <= 0;
	end else if (job_reject) begin
		job_status <= 3;
		job_error <= |outcome[3:0] ? outcome : 32'd7;
	end else if (job_launch)
		job_executing <= 1;
	else if (job_executing) begin
		if (validation_fwd.event_kind == 1) result_base <= ev[23:0];
		if (validation_fwd.event_kind == 2) begin
			if (!ev[31])
				result_stride <= ev[23:0];
			else begin
				result_width <= ev[12:0];
				result_size <= ev[25:13] * ev[12:0];
				has_result <= 1;
			end
		end
	end else if (download_rev.done && download_rev.fault && job_status == 2) begin
		job_status <= 3;
		job_error <= 10;
	end
end

// Walk logical bytes without a divider. At most one vector is outstanding.
// Reserve one word before issue and combine sub-word tails across rows.
typedef enum logic [2:0] {EMPTY, SEEK_ROW, PREPARE, OFFER_READ, WAIT_READ} download_state_t;
download_state_t dl_state;
logic [31:0] fifo_words [0:15];
logic [3:0] dl_head, dl_tail;
logic [23:0] dl_row;
logic [24:0] dl_column;
logic [1:0] dl_used;
logic [2:0] dl_take;
logic [31:0] dl_partial;
logic dl_drop;
wire [12:0] dl_room = result_width - dl_column[12:0];
wire [2:0] dl_space = 3'd4 - {1'b0,dl_used};
wire [2:0] dl_chunk = dl_room < dl_space ? dl_room[2:0] : dl_space;
wire [2:0] dl_count = dl_left < dl_chunk ? dl_left[2:0] : dl_chunk;
wire [23:0] dl_address = dl_row + dl_column[23:0];
wire [31:0] dl_data = dl_partial | (download_rev.data << {dl_used,3'd0});
wire dl_reply = dl_state == WAIT_READ && download_rev.done;
wire dl_bad = dl_reply && download_rev.fault;
wire dl_end = dl_left == dl_take;
wire dl_push = dl_reply && !dl_bad && !dl_drop && (dl_end || dl_space == dl_take);
assign dl_word = fifo_words[dl_head];
assign download_busy = dl_state != EMPTY;
assign download_fwd.valid = dl_state == OFFER_READ;
assign download_fwd.mask = 4'hf >> (4 - dl_take);
assign download_fwd.address = {dl_address+24'd3,dl_address+24'd2,dl_address+24'd1,dl_address};

always_ff @(posedge clk) begin
	if (reset || job_stop || dl_bad) begin
		dl_first <= 0;
		dl_length <= 0;
		dl_remaining <= 0;
		dl_left <= 0;
		dl_level <= 0;
		dl_head <= 0;
		dl_tail <= 0;
	end else begin
		if (action && off=='h37c) dl_first <= d;
		if (action && off=='h380) dl_length <= d;
		if (dl_begin) begin
			dl_remaining <= dl_length;
			dl_left <= dl_length;
		end
		if (dl_push) begin
			fifo_words[dl_tail] <= dl_data;
			dl_tail <= dl_tail + 1'b1;
		end
		if (dl_pop) begin
			dl_head <= dl_head + 1'b1;
			dl_remaining <= dl_remaining > 4 ? dl_remaining - 4 : 0;
		end
		if (dl_pop != dl_push) dl_level <= dl_pop ? dl_level - 1'b1 : dl_level + 1'b1;
		if (dl_reply && !dl_drop) dl_left <= dl_left - dl_take;
	end
end

always_ff @(posedge clk) begin
	if (reset) begin
		dl_state <= EMPTY;
		dl_drop <= 0;
	end else if (job_stop && (dl_state == OFFER_READ || dl_state == WAIT_READ)) begin
		dl_drop <= 1;
		if (dl_state == OFFER_READ && download_rev.ready) dl_state <= WAIT_READ;
		if (dl_reply) dl_state <= EMPTY;
	end else if (job_stop || dl_bad)
		dl_state <= EMPTY;
	else case (dl_state)
		EMPTY: if (dl_begin) begin
			dl_row <= result_base;
			dl_column <= dl_first[24:0];
			dl_used <= 0;
			dl_partial <= 0;
			dl_drop <= 0;
			dl_state <= SEEK_ROW;
		end
		SEEK_ROW: if (dl_column >= result_width) begin
			dl_row <= dl_row + result_stride;
			dl_column <= dl_column - result_width;
		end else dl_state <= PREPARE;
		PREPARE: if (dl_level < 16) begin
			dl_take <= dl_count;
			dl_state <= OFFER_READ;
		end
		OFFER_READ: if (download_rev.ready) dl_state <= WAIT_READ;
		WAIT_READ: if (dl_reply) begin
			dl_used <= dl_push ? 0 : dl_used + dl_take[1:0];
			dl_partial <= dl_push ? 0 : dl_data;
			dl_column <= dl_column + dl_take;
			dl_state <= dl_end || dl_drop ? EMPTY : SEEK_ROW;
		end
		default: dl_state <= EMPTY;
	endcase
end
