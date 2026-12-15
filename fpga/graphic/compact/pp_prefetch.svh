// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Enter one record per pair. A texture record also reserves one reply
// until it reaches the execution head. Neither queue can exceed eight.
logic [3:0] pair_in, pair_out, sample_in, sample_out;
logic offered;
wire pairs_empty = pair_in == pair_out;
wire pairs_full = pair_in == (pair_out ^ 4'd8);
wire stream_advance = texture_mode && !pairs_full &&
	(plain || (front == TEX_ADDR && (!offered || req_ready)));
wire stream_tex = stream_advance && front == TEX_ADDR;
wire [3:0] tex_high;
wire tex_byte;
(* ramstyle="MLAB, no_rw_check" *) logic [65:0] pairs [0:7];
(* ramstyle="MLAB, no_rw_check" *) logic [32:0] samples [0:7];
wire [65:0] record = pairs[pair_out[2:0]];
wire [32:0] texel = samples[sample_out[2:0]];
wire has_tex = record[65];
wire tex_pop = texture_mode && available && !pairs_empty &&
	(!has_tex || sample_out != sample_in);
wire tex_error = tex_pop && has_tex && texel[32];
wire stream_wait = texture_mode && !pairs_empty;
logic [31:0] fetched;

always_ff @(posedge clk) begin
	if (reset || !texture_mode) begin
		pair_in <= 0;
		pair_out <= 0;
		sample_in <= 0;
		sample_out <= 0;
		offered <= 0;
	end else begin
		if (stream_tex || req_ready) offered <= stream_tex;
		if (stream_advance) begin
			pairs[pair_in[2:0]] <= {stream_tex,tex_byte,tex_high,
				pc == final_pc,mask,gx,gy,fetch[27:25],next_alu};
			pair_in <= pair_in + 1'b1;
		end
		if (rsp_valid) begin
			samples[sample_in[2:0]] <= {rsp_fault,rsp_data[31:0]};
			sample_in <= sample_in + 1'b1;
		end
		if (tex_pop) begin
			pair_out <= pair_out + 1'b1;
			if (has_tex) sample_out <= sample_out + 1'b1;
		end
	end
end

// The cache zeroes missing lanes. Retain the per-lane nibble selector
// in the request record since the sampler may be several pairs ahead.
genvar n;
generate for (n=0;n<4;n++) begin : unpack_tex
	wire [7:0] raw = texel[n*8+:8];
	always_ff @(posedge clk)
		if (tex_pop)
			fetched[n*8+:8] <= record[64] ? raw :
				{4'd0,record[60+n] ? raw[7:4] : raw[3:0]};
end
endgenerate
