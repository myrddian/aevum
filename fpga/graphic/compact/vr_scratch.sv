// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module vr_scratch (
	`include "scratch_ports.svh"
);
	wire [1:0] op = local_fwd.op, space = local_copy_fwd.space;
	wire [63:0] payload = local_fwd.payload;
	wire [3:0] mask = local_fwd.mask, be = local_copy_fwd.be;
	wire [13:0] wi = local_copy_fwd.word_index;
	wire [31:0] data = local_copy_fwd.data;
	wire ti,mi,bi,tr,mr,td,md,bd;
	wire [31:0] tq,bq;
	wire [63:0] mq;
	wire init = ti && mi && bi && !reset;
	assign scrub_fwd.initialized = init;

	// Resource 0 is input, 1 is map, 2 is the dual-port band store.
	wire [1:0] pr = op == 3 ? 2'd2 : op == 1 ? 2'd1 : 2'd0;
	wire [1:0] br = space[1] ? 2'd2 : space;
	logic pp_busy, bl_busy, prefer_copy;
	logic [1:0] p_held, b_held, saved_op;
	logic p_bad,b_bad,p_write,b_write;
	logic [13:0] saved_wi;
	logic [3:0] saved_be;
	logic [31:0] saved_data;
	// Op 3 with zero mask normally reads a word. Bit 14 selects a span.
	wire span_request = op == 3 && mask == 0 && payload[14];
	logic clearing;
	logic [13:0] fill_pos;
	logic [7:0] fill_rem, fill_color;
	logic [3:0] leading, trailing;
	wire [3:0] fill_be = leading & (fill_rem == 0 ? trailing : 4'hf);
	wire alongside = clearing && br == 2 && space[0] != fill_pos[13] && be == 0;
	wire band_conflict = pr == 2 && br == 2 &&
		(payload[13] == space[0] || (((|mask) || span_request) == (|be)));
	// Band writes commit on acceptance. Acknowledging a committed
	// write holds neither RAM port. A returning read uses only its latch.
	wire word_write = pr == 2 && |mask;
	wire p_reuse = pp_busy && p_write && !p_bad;
	wire b_return = bl_busy && b_held == 2 && !b_write;
	wire p_candidate = init && (!pp_busy || (p_reuse && word_write)) &&
		(!(bl_busy && b_held == pr) || b_return) &&
		(pr == 0 ? tr : pr == 1 ? mr : 1'b1);
	// A band reply consumes the previous read latch, freeing the
	// synchronous read port for the next copy word on this same edge.
	wire b_reuse = b_return && !b_bad && bd && br == 2 && be == 0;
	wire b_candidate = init && (!bl_busy || b_reuse) &&
		(!(pp_busy && p_held == br) || alongside || p_reuse) &&
		(br == 0 ? tr : br == 1 ? mr : 1'b1);
	// TRAM and map grants depend only on the resource and requester.
	// Only the dual-port band store needs the bank and access direction.
	wire p_priority = p_candidate && local_fwd.valid && !prefer_copy;
	wire b_priority = b_candidate && local_copy_fwd.valid && prefer_copy;
	wire p_mem_ready = p_candidate && pr != 2 && !(pr == br && b_priority);
	wire b_mem_ready = b_candidate && br != 2 && !(pr == br && p_priority);
	wire p_band_ready = p_candidate && pr == 2 && !(band_conflict && b_priority);
	wire b_band_ready = b_candidate && br == 2 && !(band_conflict && p_priority);
	wire p_ready = p_mem_ready || p_band_ready;
	wire b_ready = b_mem_ready || b_band_ready;
	wire pt = p_ready && local_fwd.valid;
	wire bt = b_ready && local_copy_fwd.valid;
	wire [3:0] bad_map;
	wire pf = (op == 1 && |(bad_map & mask)) || (op == 2 && (payload[15:0] > 16'hfffc || mask != 15));
	wire bf = (space == 1 && |wi[13:12]) || (space[1] && wi[13]);
	// Drive each store from its own grant on the acceptance edge.
	wire p_mem = p_mem_ready && local_fwd.valid && !pf;
	wire b_mem = b_mem_ready && local_copy_fwd.valid && !bf;
	wire p_band = p_band_ready && local_fwd.valid;
	wire b_band = b_band_ready && local_copy_fwd.valid && !bf;
	wire p_reply = p_bad || p_write || (p_held == 0 ? td : p_held == 1 ? md : bd);
	wire p_finish = pp_busy && (clearing ? fill_rem == 0 : p_reply);
	wire b_finish = bl_busy && (b_bad || (b_write && b_held != 1) ||
		(b_held == 0 ? td : b_held == 1 ? md : bd));

	always_ff @(posedge clk) begin
		if (reset) begin
			pp_busy <= 0;
			bl_busy <= 0;
			prefer_copy <= 0;
		end else begin
			if (pt || bt) prefer_copy <= pt;
			if (pt || p_finish) pp_busy <= pt;
			if (bt || b_finish) bl_busy <= bt;
			if (pt) begin
				p_bad <= pf;
				p_held <= pr;
				p_write <= op == 3 && |mask;
				saved_op <= op;
			end
			if (bt) begin
				b_bad <= bf;
				b_held <= br;
				b_write <= |be;
				saved_wi <= wi;
				saved_be <= be;
				saved_data <= data;
			end
		end
	end

	wire [63:0] ta,expanded;
	wire [51:0] ma;
	wire [31:0] map_merge;
	wire tw = b_mem && space == 0 && |be;
	wire mw = bl_busy && !b_bad && b_held == 1 && b_write && md;
	genvar i;
	generate for (i=0;i<4;i++) begin : lane
		wire [15:0] addr = payload[i*16+:16];
		assign bad_map[i] = |addr[15:14] || addr[0];
		assign ta[i*16+:16] = b_mem && br == 0 ? {wi,i[1:0]} :
			op == 2 ? payload[15:0]+16'(i) : addr;
		assign expanded[i*16+:16] = {8'd0,tq[i*8+:8]};
		assign ma[i*13+:13] = b_mem && br == 1 ? {wi[11:0],i[0]} : addr[13:1];
		assign map_merge[i*8+:8] = saved_be[i] ? saved_data[i*8+:8] : mq[i*8+:8];
	end endgenerate

	// Arbitration reserves the store until its reply. Present one stable
	// vector to each bank selector, including on a simultaneous PP/copy pair.
	logic read_input, read_map;
	logic [3:0] input_mask, map_mask;
	logic [63:0] input_addresses;
	logic [51:0] map_addresses;
	always_ff @(posedge clk) begin
		read_input <= (p_mem && pr == 0) || (b_mem && br == 0 && be == 0);
		read_map <= (p_mem && pr == 1) || (b_mem && br == 1);
		input_mask <= b_mem && br == 0 ? 4'hf : mask;
		map_mask <= b_mem && br == 1 ? 4'd3 : mask;
		input_addresses <= ta;
		map_addresses <= ma;
	end

	vr_refill input_store (
		.demand_fwd,.demand_rev,.read_data_fwd,.fill_fwd,.fill_rev,.cache_fwd,
		.clk,.reset,.initialized(ti),
		.rd_valid(read_input),.rd_mask(input_mask),.rd_addr(input_addresses),
		.rd_ready(tr),.rd_done(td),.rd_data(tq),
		.wr_row(wi[13:1]),.wr_mask(!tw ? 8'd0 : wi[0] ? {be,4'd0} : {4'd0,be}),
		.wr_data({2{data}})
	);
	// Read every map store first. Preserve the untouched byte of each halfword.
	risk_mapram map_store (
		.clk,.reset,.initialized(mi),
		.rd_valid(read_map),.rd_mask(map_mask),.rd_addr(map_addresses),
		.rd_ready(mr),.rd_done(md),.rd_data(mq),
		.wr_row(saved_wi[11:1]),.wr_mask(!mw ? 4'd0 : saved_wi[0] ? 4'hc : 4'h3),
		.wr_data({2{map_merge}})
	);
	always_ff @(posedge clk) begin
		if (reset)
			clearing <= 0;
		else if (p_band && span_request) begin
			clearing <= 1;
			fill_color <= payload[34:27];
			leading <= 4'hf << payload[26:25];
			trailing <= 4'hf >> (2'd3 - payload[24:23]);
			fill_rem <= payload[22:15];
			fill_pos <= payload[13:0];
		end else if (clearing) begin
			leading <= 4'hf;
			fill_pos <= fill_pos + 1'b1;
			fill_rem <= fill_rem - 1'b1;
			if (fill_rem == 0) clearing <= 0;
		end
	end

	wire [13:0] b_addr = {space[0],wi[12:0]};
	risk_bands band_store (
		.clk,.reset,.initialized(bi),
		.read((p_band && mask == 0 && !span_request) || (b_band && be == 0)),
		.raddr(b_band && be == 0 ? b_addr : payload[13:0]),
		.waddr(clearing ? fill_pos : b_band && |be ? b_addr : payload[13:0]),
		.data(clearing ? {4{fill_color}} : b_band && |be ? data : payload[63:32]),
		.enable(clearing && !reset ? fill_be : b_band && |be ? be : p_band ? mask : 4'd0),.valid(bd),.value(bq)
	);
	wire [63:0] p_result = saved_op == 1 ? mq : saved_op == 0 ? expanded :
		{32'd0,saved_op == 2 ? tq : bq};
	assign local_rev = {p_ready,p_finish,p_finish && p_bad,p_result};
	assign local_copy_rev = {b_ready,b_finish,b_finish && b_bad,
		b_held == 0 ? tq : b_held == 1 ? mq[31:0] : bq};
endmodule
