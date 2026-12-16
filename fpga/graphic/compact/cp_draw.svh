// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

wire [23:0] store_address = band_base + band_product;
// ENDB starts below 4 MiB and spans at most 1023 strides
// of 4095 bytes plus 1024 bytes. High-half inputs cannot alias it.
wire [7:0] sampled = managed & (need_tex | need_four | need_map);
always_ff @(posedge clk) begin
	if (reset || launch)
		stored_low <= 0;
	else if (blit_take)
		stored_low <= store_band && store_address[23:22] == 0 && ~|band_stride[23:12];
	if (state == POS)
		wait_vram <= |(sampled & (stored_low ? ~high_input : 8'hff));
end

always_comb case (beat)
	0: band_word = {26'd0,bank ? 3'd4 : 3'd3,3'd1};
	1: band_word = 0;
	2: band_word = {8'd0,store_address};
	3: band_word = visible_rows == 1 ? 0 : {19'd0,pitch};
	4: band_word = visible_rows == 1 ? 0 : {8'd0,band_stride};
	default: band_word = {8'd0,visible_rows[11:0]-1'b1,target_bytes[11:0]-1'b1};
endcase
wire affine = sprite_words[3][1];
wire [31:0] pos = sprite_words[0];
wire [31:0] pivot = sprite_words[1];
wire [31:0] shape = sprite_words[2];
wire [31:0] off = sprite_words[8];
wire [31:0] dims = sprite_words[9];
wire [4:0] spr_idx = u < 4 ? u+5'd24 : u+5'd14;
wire [31:0] spr_uniform = u < 4 || affine ? sprite_words[u[3:0]] : initial_u(spr_idx);
wire [12:0] origin = {2'b0,target_width};
wire [12:0] row_delta = upper - band_top;
wire [10:0] row_words = pitch[12:2];
assign row_addr = state == LUT_REQ ? d0[23:0] : row_base + row_product + {18'd0,ri,2'b0};

task automatic draw_box;
	begin
		if (op == DRAW) begin
			x0 <= sext(arg0[15:0]);
			y0 <= sext(arg0[31:16]);
			w <= arg1[12:0];
			h <= arg1[28:16];
		end else if (affine) begin
			x0 <= sext(pos[15:0]) + sext(off[15:0]);
			y0 <= sext(pos[31:16]) + sext(off[31:16]);
			w <= {2'd0,dims[10:0]} + 1'b1;
			h <= {2'd0,dims[26:16]} + 1'b1;
		end else begin
			x0 <= sext(pos[15:0]) - sext(pivot[15:0]);
			y0 <= sext(pos[31:16]) - sext(pivot[31:16]);
			w <= {4'd0,shape[21:16],3'd0} + 13'd8;
			h <= {4'd0,shape[29:24],3'd0} + 13'd8;
		end
		state <= CLIP;
	end
endtask
task automatic finish_row;
	begin
		if ({1'b0,cursor_y}+13'd1 == lower)
			state <= ADVANCE;
		else begin
			cursor_y <= cursor_y + 1'b1;
			cursor_x <= left[9:2];
			row_word <= row_word + {2'b0,row_words};
			ri <= 0;
			state <= row_count == 0 ? GROUP : ROW;
		end
	end
endtask

task automatic render_step;
	begin
		case (state)
			CHECK_INPUT: if (check_slot == 8) begin
				if (row_count != 0 && uniform_managed && row_base < target_end && band_base < row_end)
					refuse(TRANSFER);
				else begin
					populated <= 1;
					state <= DRAW_BOX;
				end
			end else if (managed[check_slot[2:0]] && bound_start[check_slot[2:0]] < target_end &&
				band_base < bound_end[check_slot[2:0]])
				refuse(TRANSFER);
			else
				check_slot <= check_slot + 1'b1;
			BAND_PREP: state <= BAND_CHECK;
			BAND_CHECK: if (band_size > 32768)
				refuse(BOUNDS);
			else
				state <= ADVANCE;
			SPR_U: begin
				config_word({4'd0,spr_idx},spr_uniform,u == 7 ? DRAW_BOX : SPR_U);
				u <= u + 1'b1;
			end
			DRAW_BOX: draw_box();
			CLIP: begin
				x1 <= x0 + $signed({5'd0,w});
				y1 <= y0 + $signed({5'd0,h});
				state <= CLIPPED;
			end
			CLIPPED: begin
				left <= x0 < 0 ? 0 : x0[12:0];
				upper <= y0 < $signed({5'd0,band_top}) ? band_top : y0[12:0];
				right <= x1 > $signed({5'd0,origin}) ? origin : x1[12:0];
				lower <= y1 > $signed({5'd0,bottom}) ? bottom : y1[12:0];
				if (x0 >= $signed({5'd0,origin}) || y0 >= $signed({5'd0,bottom}) ||
					x1 <= 0 || y1 <= $signed({5'd0,band_top}))
					state <= ADVANCE;
				else
					state <= POS;
			end
			// Drain at the next draw, leaving the walker free to decode ENDB
			// and report the same fault location as a single-group PP.
			POS: if (pp_free) begin
				cursor_x <= left[9:2];
				cursor_y <= upper[11:0];
				row_word <= row_delta * row_words;
				ri <= 0;
				state <= ROW;
			end
			ROW: state <= row_enabled && ri < row_count ? ROW_REQ : GROUP;
			ROW_REQ: if (row_take) state <= ROW_WAIT;
			ROW_WAIT: if (row_done) begin
				config_word({4'd0,row_first}+{5'd0,ri},row_data,ROW);
				ri <= ri + 1'b1;
			end
			GROUP: if (group_take) begin
				if (!constant_program && {3'd0,cursor_x,2'd0}+13'd4 < right)
					cursor_x <= cursor_x + 1'b1;
				else if (row_enabled) begin
					ri <= 0;
					state <= RESTORE;
				end else
					finish_row();
			end
			RESTORE: if (ri == row_count)
				finish_row();
			else
				state <= RESTORE_Q;
			RESTORE_Q: begin
				config_word({4'd0,row_first}+{5'd0,ri},shadow_q,RESTORE);
				ri <= ri + 1'b1;
			end
			SEND: if (blit_valid && blit_ready) begin
				beat <= beat + 1'b1;
				if (beat == 5) begin
					if (store_band)
						close_band();
					else
						state <= ADVANCE;
				end
			end
			default: state <= FAULT;
		endcase
	end
endtask
