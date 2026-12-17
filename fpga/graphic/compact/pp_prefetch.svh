// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Two sample reservations per context. Replies are ordered by the cache,
// independent of the order in which the four-lane array runs the pairs.
`ifdef PP_EIGHT
localparam int CONTEXTS = 8;
`else
localparam int CONTEXTS = 12;
`endif
logic [CONTEXTS-1:0] live, busy, complete_group, trapped, current_slot, wants, ahead;
logic [CONTEXTS-1:0] distant;
logic [3:0] first_ctx, next_ctx;
logic [7:0] group_pc [0:CONTEXTS-1];
logic [23:0] location [0:CONTEXTS-1];
logic [2*CONTEXTS-1:0] reserved, returned;
logic [7:0] sample_pc [0:31];
logic [31:0] sample_data [0:2*CONTEXTS-1];
logic [4:0] tag_in, tag_out, fetching_slot;
logic [9:0] tags [0:31];
logic offered;
wire [3:0] tex_high;
wire tex_byte;
// DECODE overlaps the old row multiply. SEED can overlap the final sum.
// Keep tx, ty and eligible stable until the sum has been registered.
logic row_pending, sum_pending;
logic [4:0] sum_slot;
logic [2:0] sum_binding;
logic sum_byte;
wire stream_tex = texture_mode && sum_pending && (!offered || req_ready);
wire hold_coords = texture_mode && front == NORMALIZE && sum_pending && !stream_tex;
wire finish_coords = texture_mode && ((front == NORMALIZE && !hold_coords && !slow_wrap) ||
	(front == DIV_END && axis_y));
always_ff @(posedge clk) begin
	if (reset || !texture_mode) begin
		row_pending <= 0;
		sum_pending <= 0;
	end else begin
		row_pending <= finish_coords;
		if (row_pending || stream_tex) sum_pending <= row_pending;
		if (finish_coords) begin
			sum_slot <= fetching_slot;
			sum_binding <= binding_s;
			sum_byte <= tex_byte;
		end
	end
end
wire [9:0] response_tag = tags[tag_out];
wire [4:0] slot_done = response_tag[9:5];
wire [3:0] fault_id = slot_done[4:1];
wire [31:0] unpacked_sample;
genvar lane_id;
generate for (lane_id=0;lane_id<4;lane_id++) begin : unpack_tex
	wire [7:0] raw = rsp_data[lane_id*8+:8];
	assign unpacked_sample[lane_id*8+:8] = response_tag[4] ? raw :
		{4'd0,response_tag[lane_id] ? raw[7:4] : raw[3:0]};
end endgenerate

// Circular admission order. A failed group fences younger work while
// older groups remain eligible, including their remaining TEX.REG reads.
function automatic [3:0] oldest(input logic [15:0] candidates);
	logic [15:0] upper, pick;
	begin
		upper = candidates & (16'hffff << first_ctx);
		pick = |upper ? upper : candidates;
		pick = pick & (~pick + 16'd1);
		oldest = {|pick[15:8],|(pick & 16'hf0f0),|(pick & 16'hcccc),|(pick & 16'haaaa)};
	end
endfunction
wire [CONTEXTS-1:0] want_t, want_i;
wire [3:0] fault_age = fault_id - first_ctx;
logic [CONTEXTS-1:0] killed;
wire [4:0] slot [0:CONTEXTS-1], look [0:CONTEXTS-1];
genvar c;
generate for (c=0;c<CONTEXTS;c++) begin : candidates
	wire [3:0] age = c[3:0] - first_ctx;
	wire enabled = live[c] && !complete_group[c] && !killed[c];
	always_ff @(posedge clk) begin
		if (reset || !texture_mode) killed[c] <= 0;
		else if (rsp_valid && rsp_fault && age >= fault_age) killed[c] <= 1;
	end
	assign slot[c] = {c[3:0],current_slot[c]};
	wire missing = wants[c] && !reserved[slot[c]];
	assign look[c] = {c[3:0],current_slot[c] ^ (wants[c] && !missing)};
	assign want_t[c] = enabled && (missing || (ahead[c] && !reserved[look[c]]));
	assign want_i[c] = enabled && !busy[c] && (!wants[c] || returned[slot[c]]);
end endgenerate
wire [3:0] t_id = oldest(want_t);
wire [4:0] t_slot = look[t_id];
wire t_start = texture_mode && (front == IDLE || finish_coords) && |want_t;
wire next_sample = !wants[t_id] || reserved[slot[t_id]];
wire [7:0] t_pc = group_pc[t_id] + (next_sample ? (distant[t_id] ? 8'd2 : 8'd1) : 8'd0);
wire [3:0] i_id = oldest(want_i);
wire t_read = texture_mode && front == DECODE && reg_fetch;
wire i_start = texture_mode && |want_i && (!t_read || !r_valid);
wire admit = launch && texture_mode;
wire w_fetch;
logic [3:0] r_id, x_id, w_id;
wire [4:0] w_slot = slot[w_id];
wire [4:0] r_slot = slot[r_id];
`ifdef VERILATOR
always_ff @(posedge clk)
	if (!reset && texture_mode && i_start && wants[i_id])
		assert(sample_pc[slot[i_id]] == group_pc[i_id]);
`endif

always_ff @(posedge clk) begin
	if (reset || !texture_mode) begin
		reserved <= 0;
		returned <= 0;
		tag_in <= 0;
		tag_out <= 0;
		offered <= 0;
	end else begin
		if (stream_tex || req_ready) offered <= stream_tex;
		if (t_start) begin
			fetching_slot <= t_slot;
			reserved[t_slot] <= 1;
			sample_pc[t_slot] <= t_pc;
		end
		if (stream_tex) begin
			tags[tag_in] <= {sum_slot,sum_byte,tex_high};
			tag_in <= tag_in + 1'b1;
		end
		if (rsp_valid) begin
			sample_data[slot_done] <= unpacked_sample;
			returned[slot_done] <= 1;
			tag_out <= tag_out + 1'b1;
		end
		if (w_fetch) begin
			reserved[w_slot] <= 0;
			returned[w_slot] <= 0;
		end
	end
end
