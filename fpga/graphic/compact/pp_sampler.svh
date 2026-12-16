// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// One multiplier for four signed affine terms. Keep the fractions until sampling.

logic signed [17:0] centre_x, centre_y;
logic signed [51:0] seed_x, seed_y;
// Keep the seed at its current coordinate across independent lookups
// in the same group. Step only when the following group decodes TEX.
logic [7:0] seed_group;
logic [11:0] seed_row;
logic seed_valid, seed_sprite;
wire adjacent = seed_group != 255 && gx == seed_group+1'b1;
assign reuse_seed = mode == 1 && seed_valid && (adjacent || seed_group == gx) && seed_row == gy &&
	seed_sprite == (fop == SPR);

always_ff @(posedge clk) begin
	if (reset || (idle && cfg_we) || (front == SEED && mode == 1))
		seed_valid <= 0;
	else if (front == SPREAD) begin
		seed_valid <= 1;
		seed_group <= gx;
		seed_row <= gy;
		seed_sprite <= fop == SPR;
	end
end
logic signed [49:0] product;
wire signed [31:0] coeff = $signed(uniforms[{3'b100, term} + 5'd2]);
wire signed [17:0] factor = term[0] ? centre_y : centre_x;
wire signed [17:0] dx = $signed({8'b0, gx, 2'b0}) - (fop == SPR ?
	$signed({{2{uniforms[24][15]}}, uniforms[24][15:0]}) : 18'sd0);
wire signed [17:0] dy = $signed({6'b0, gy}) - (fop == SPR ?
	$signed({{2{uniforms[24][31]}}, uniforms[24][31:16]}) : 18'sd0);
wire signed [17:0] px = $signed({{2{uniforms[25][15]}}, uniforms[25][15:0]});
wire signed [17:0] py = $signed({{2{uniforms[25][31]}}, uniforms[25][31:16]});
wire [31:0] layer = uniforms[17];
wire [31:0] sprite = uniforms[26];
wire [31:0] flips = uniforms[27];
logic [31:0] dims, fmt;
wire [12:0] width = {1'b0, dims[11:0]} + 13'd1;
wire [12:0] height = {1'b0, dims[27:16]} + 13'd1;
wire [9:0] spr_w = {1'b0, sprite[21:16], 3'd0} + 10'd8;
wire [9:0] spr_h = {1'b0, sprite[29:24], 3'd0} + 10'd8;
wire [10:0] map_w = 11'd256 << layer[5:4];
wire [10:0] map_h = 11'd256 << layer[7:6];
wire [12:0] side_x = fop == SPR ? {3'b0, spr_w} : fop == TILE ? {2'b0, map_w} : width;
wire [12:0] side_y = fop == SPR ? {3'b0, spr_h} : fop == TILE ? {2'b0, map_h} : height;
wire wrap = fop == TILE ? (mode == 0 || layer[13]) : fop == TEX && fmt[25];
wire map_ok = fop != TILE || (layer[5:4] != 3 && layer[7:6] != 3);
logic [3:0] outside_xy, eligible;
assign slow_wrap = fop == TEX && fmt[25] && |(outside_xy & mask) &&
	(|(width & (width - 13'd1)) || |(height & (height - 13'd1)));

always_ff @(posedge clk) begin
	if (front == DECODE) begin
		dims <= shape[binding_s];
		fmt <= layout_word[binding_s];
	end
	if (front == SEED && mode == 1) begin
		term <= 0;
		centre_x <= (dx <<< 1) + 18'sd1;
		centre_y <= (dy <<< 1) + 18'sd1;
		seed_x <= fop == SPR ? {{17{px[17]}}, px, 17'd0} :
			{{19{uniforms[22][31]}}, uniforms[22], 1'b0};
		seed_y <= fop == SPR ? {{17{py[17]}}, py, 17'd0} :
			{{19{uniforms[23][31]}}, uniforms[23], 1'b0};
	end
	if (front == MULTIPLY)
		product <= coeff * factor;
	if (front == DECODE && memory_op && reuse_seed && adjacent) begin
		seed_x <= seed_x + {{17{uniforms[18][31]}}, uniforms[18], 3'b0};
		seed_y <= seed_y + {{17{uniforms[20][31]}}, uniforms[20], 3'b0};
	end
	if (front == ACCUM) begin
		term <= term + 1'b1;
		if (term[1])
			seed_y <= seed_y + {{2{product[49]}}, product};
		else
			seed_x <= seed_x + {{2{product[49]}}, product};
	end
	if (front == NORMALIZE && !hold_coords) begin
		axis_y <= 0;
		eligible <= mask & {4{map_ok}} & (outside_xy ^ 4'hf | {4{wrap}});
	end
	if (front == DIV_INIT)
		remaining <= 35;
	else if (front == DIV_STEP)
		remaining <= remaining - 1'b1;
	if (front == DIV_END)
		axis_y <= 1;
end

// TILE and REMAP are dependent backend requests. Both have exclusive
// use of the request registers while the next address is being formed.
wire send_tex = (handoff && front == TEX_ADDR) || stream_tex;
wire [3:0] fits_row;
wire [12:0] input_bytes = fetch[19] ? 13'd4 : fetch[18] ? 13'd2 : 13'd1;
assign tex_byte = fmt[24];
wire send_sprite = handoff && front == SPR_ADDR;
wire send_map = handoff && front == MAP_ADDR;
wire send_tile = phase == TILE_ADDR;
wire send_remap = phase == EVALUATE && aop == 18;
always_ff @(posedge clk)
	if (handoff) byte_tex <= fop == TEX && fmt[24];

// Offsets are relative to the selected binding. No CPU bus addresses enter here.
always_ff @(posedge clk) begin
	case (1'b1)
		send_map: begin
			req_kind <= MAP_WORD;
			req_slot <= fetch[19:17];
			req_mask <= eligible;
		end
		send_tex, send_sprite, send_tile: begin
			req_kind <= INPUT_BYTE;
			req_slot <= stream_tex ? sum_binding : binding_s;
			req_mask <= send_tile ? present : eligible & (send_tex && !texture_mode ? fits_row : 4'hf);
		end
		send_remap: begin
			req_kind <= REMAP_BYTE;
			req_slot <= {1'b0, alu[1:0]};
			req_mask <= exec_mask;
		end
		default: ;
	endcase
end

function automatic logic [34:0] point(
	input logic [51:0] seed,
	input logic [31:0] step_value,
	input logic [1:0] lane_index
);
	logic signed [51:0] delta, raw;
	begin
		delta = $signed({{19{step_value[31]}}, step_value, 1'b0});
		raw = $signed(seed) + (lane_index[0] ? delta : 0) + (lane_index[1] ? delta <<< 1 : 0);
		point = raw[51:17];
	end
endfunction

for (i = 0; i < 4; i = i + 1) begin : sampler
	logic [34:0] sx, sy;
	logic [11:0] tx, ty;
	wire [17:0] linear_x = fop == SPR ? dx + px : {2'b0, uniforms[16][15:0]} + {8'd0, gx, 2'd0};
	wire [17:0] linear_y = fop == SPR ? dy + py : {2'b0, uniforms[16][31:16]} + {6'd0, gy};
	assign outside_xy[i] = sx >= {22'd0, side_x} || sy >= {22'd0, side_y};
	// Four restoring remainders share one axis counter. Negative exact multiples give 0.
	logic [34:0] dividend;
	logic [12:0] residue;
	logic negative;
	wire [34:0] coord = axis_y ? sy : sx;
	wire [12:0] divisor = axis_y ? height : width;
	// abs(coordinate) < 2*side means at most one subtraction.
	// Reuse the restoring step's subtractor. Leave the dividend intact
	// for the exact 35-bit fallback when any active lane is further out.
	assign near_wrap[i] = dividend[34:1] < {21'd0,divisor};
	wire [12:0] trial = front == DIV_TRY ? dividend[12:0] : {residue[11:0], dividend[34]};
	wire [12:0] reduced = negative && residue != 0 ? divisor - residue : residue;
	always_ff @(posedge clk) begin
		if (front == SEED) begin
			sx <= mode == 2 ? {{3{arg_a[i][31]}}, arg_a[i]} :
				{{17{linear_x[17]}}, linear_x} + 35'(i);
			sy <= mode == 2 ? {{3{arg_b[i][31]}}, arg_b[i]} :
				{{17{linear_y[17]}}, linear_y};
		end
		if (front == SPREAD) begin
			sx <= point(seed_x, uniforms[18], i[1:0]);
			sy <= point(seed_y, uniforms[20], i[1:0]);
		end
		if (front == NORMALIZE && !hold_coords) begin
			// Mask only on an actual overflow. In-range coordinates may have arbitrary sides.
			tx <= sx[11:0] & (sx >= {22'd0, side_x} ? side_x[11:0] - 1'b1 : 12'hfff);
			ty <= sy[11:0] & (sy >= {22'd0, side_y} ? side_y[11:0] - 1'b1 : 12'hfff);
		end
		if (front == DIV_INIT) begin
			negative <= coord[34];
			dividend <= coord[34] ? -coord : coord;
			residue <= 0;
		end
		if (front == DIV_STEP)
			dividend <= dividend << 1;
		if (front == DIV_STEP || (front == DIV_TRY && all_near)) begin
			residue <= trial >= divisor ? trial - divisor : trial;
		end
		if (front == DIV_END) begin
			if (axis_y)
				ty <= reduced[11:0];
			else
				tx <= reduced[11:0];
		end
	end

	logic [23:0] row_base;
	assign fits_row[i] = {1'b0,tx} + input_bytes <= width;
	logic [8:0] obj_x, obj_y;
	logic [12:0] tile_row;
	logic [14:0] map_row;
	wire [8:0] flipped_y = flips[3] ? spr_h[8:0] - 1'b1 - ty[8:0] : ty[8:0];
	wire [12:0] tile_id = sprite[12:0] + tile_row + {7'd0, obj_x[8:3]};
	wire [15:0] entry = reply[i*16+:16];
	wire [2:0] tile_x = tx[2:0] ^ {3{entry[10]}};
	wire [2:0] tile_y = ty[2:0] ^ {3{entry[11]}};
	logic [3:0] bank;
	logic high;
	assign tex_high[i] = tx[0];
	wire [3:0] nibble = high ? entry[7:4] : entry[3:0];
	always_comb begin
		if (!present[i])
			sample_byte[i] = 0;
		else if (byte_tex)
			sample_byte[i] = entry[7:0];
		else
			sample_byte[i] = nibble == 0 ? 8'd0 : {bank, nibble};
	end

	always_ff @(posedge clk) begin
		if (front == ADDRESS || (texture_mode && row_pending)) begin
			row_base <= ty * fmt[23:0];
			map_row <= {2'd0, ty[9:3], 6'd0} << layer[5:4];
			obj_x <= flips[2] ? spr_w[8:0] - 1'b1 - tx[8:0] : tx[8:0];
			obj_y <= flipped_y;
			tile_row <= flipped_y[8:3] * spr_w[9:3];
		end
		case (1'b1)
			gather_more: req_offset[i*24+:24] <= req_offset[i*24+:24] + 24'd1;
			send_tex: begin
				req_offset[i*24+:24] <= row_base +
					((stream_tex ? sum_byte : fmt[24]) ? {12'd0, tx} : {13'd0, tx[11:1]});
				high <= tx[0];
				bank <= 0;
			end
			send_map: req_offset[i*24+:24] <= {9'd0, map_row} + {16'd0, tx[9:3], 1'b0};
			send_tile: begin
				req_offset[i*24+:24] <= {6'd0, layer[10:8], entry[9:0], tile_y, tile_x[2:1]};
				high <= tile_x[0];
				bank <= entry[15:12];
			end
			send_sprite: begin
				req_offset[i*24+:24] <= {6'd0, tile_id, obj_y[2:0], obj_x[2:1]};
				high <= obj_x[0];
				bank <= flips[11:8];
			end
			send_remap: req_offset[i*24+:24] <= {16'd0, arg_a[i][7:0]};
			default: ;
		endcase
	end
end
