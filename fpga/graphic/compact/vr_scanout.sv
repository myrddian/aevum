// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module vr_scanout #(
	parameter logic [31:0] FB0_BASE = 32'h31000000,
	parameter logic [31:0] FB1_BASE = 32'h31400000
) (
	`include "scanout_ports.svh"
);
	typedef enum logic [2:0] {IDLE, REQUEST, RECEIVE, SEND, WRITE_REPLY} state_t;
	state_t state;
	logic [23:0] raster_base;
	logic busy, wide, cancelling, failed, fault, done, pending, front, shown, show_wide;
	logic [2:0] blank;
	logic switching;
	wire cancel = cancelling || scan_begin_fwd.cancel;
	wire available = !busy && !pending && !switching && !failed && !reset;
	wire restart = available && scan_begin_fwd.restart && !cancel;
	assign scan_fwd.available = available;
	assign scan_fwd.done = done;
	assign scan_fwd.fault = fault;

	always_ff @(posedge clk) begin
		if (reset) raster_base <= 0;
		else if (view_fwd.valid) raster_base <= view_fwd.data;
	end

	wire [24:0] ra = {1'b0,raster_base}+{5'd0,indexed_fwd.raster_offset};
	wire invalid = ra[24] || indexed_fwd.raster_offset >= (wide ? 20'd786432 : 20'd307200);
	logic [16:0] rtag, line_req;
	logic rvalid;
	wire hit = rvalid && ra[23:7] == rtag;
	wire rd_ready = busy && !cancel && hit && !invalid;
	wire miss = indexed_fwd.valid && !hit;
	logic [63:0] rline[0:15];
	logic [63:0] rq;
	logic [2:0] rx;
	logic response;
	logic [3:0] beat;
	always_ff @(posedge clk) begin
		if (state == RECEIVE && video_rev.give) begin
			rline[beat] <= read_data_fwd.data;
		end
		rq <= rline[ra[6:3]];
		rx <= ra[2:0];
		response <= !reset && indexed_fwd.valid && rd_ready;
	end
	assign indexed_rev.ready = rd_ready;
	assign indexed_rev.done = response && !cancel && !fault;
	assign indexed_rev.raster = rq[rx*8+:8];

	// Two 32-pixel staging lines. The reader never waits for an incomplete packet.
	logic [63:0] output_ram[0:31];
	logic [63:0] packed_q;
	logic [23:0] first_rgb;
	logic [4:0] pixel;
	logic [14:0] produced, consumed;
	wire [14:0] total = wide ? 15'd24576 : 15'd9600;
	wire send = state == SEND;
	wire take_write = send && video_rev.take;
	wire [3:0] lookahead = beat + {3'b0,take_write};
	wire store_pixel = rgb_fwd.valid && rgb_rev.ready;
	assign rgb_rev.ready = busy && !cancel && produced < total && produced-consumed < 15'd2;
	always_ff @(posedge clk) begin
		packed_q <= output_ram[{consumed[0],state == IDLE ? 4'd0 : lookahead}];
		if (store_pixel && !pixel[0]) first_rgb <= rgb_fwd.rgb;
		if (store_pixel && pixel[0])
			output_ram[{produced[0],pixel[4:1]}] <= {8'd0,rgb_fwd.rgb,8'd0,first_rgb};
	end
	assign video_fwd.valid = (send || state == REQUEST) && !reset;
	assign video_fwd.area = send ? (front ? 2'd1 : 2'd2) : 2'd0;
	assign video_fwd.line_addr = send ? {2'b0,consumed} : line_req;
	assign video_fwd.data = packed_q;

	wire response_error = video_rev.fault ||
		(state == RECEIVE && video_rev.last && !(video_rev.give && beat == 15));
	wire bad_request = state == IDLE && busy && !cancel && indexed_fwd.valid && invalid;
	wire last_write = state == WRITE_REPLY && video_rev.last && consumed + 15'd1 == total;
	always_ff @(posedge clk) begin
		done <= 0;
		fault <= 0;
		if (reset) begin
			state <= IDLE;
			busy <= 0;
			cancelling <= 0;
			failed <= 0;
			pending <= 0;
			switching <= 0;
			front <= 0;
			shown <= 0;
			show_wide <= 0;
			blank <= 0;
			rvalid <= 0;
			produced <= 0;
			consumed <= 0;
			pixel <= 0;
			beat <= 0;
			wide <= 0;
		end else begin
			blank <= {blank[1:0],scaler_rev.FB_VBL};
			// Reserve through a complete scaler blank, independent of the guest.
			if (pending && blank[2:1] == 2'b01) begin
				front <= !front;
				shown <= 1;
				show_wide <= wide;
				pending <= 0;
				switching <= 1;
			end
			if (switching && blank[2:1] == 2'b10) switching <= 0;
			if (restart) begin
				busy <= 1;
				wide <= scan_begin_fwd.wide;
				rvalid <= 0;
				pixel <= 0;
				produced <= 0;
				consumed <= 0;
			end
			if (store_pixel) begin
				pixel <= pixel + 1'b1;
				if (pixel == 31) produced <= produced + 1'b1;
			end
			if (busy && scan_begin_fwd.cancel) cancelling <= 1;
			case (state)
				IDLE: if (busy) begin
					beat <= 0;
					if (cancel) begin
						busy <= 0;
						cancelling <= 0;
						done <= 1;
					end else if (miss && !invalid) begin
						line_req <= ra[23:7];
						rvalid <= 0;
						state <= REQUEST;
					end else if (produced != consumed)
						state <= SEND;
				end
				REQUEST: if (video_rev.take) state <= RECEIVE;
				RECEIVE: if (video_rev.give) begin
					beat <= beat + 1'b1;
					if (video_rev.last) begin
						rtag <= line_req;
						rvalid <= 1;
						state <= IDLE;
					end
				end
				SEND: if (video_rev.take) begin
					beat <= beat + 1'b1;
					if (beat == 15) state <= WRITE_REPLY;
				end
				WRITE_REPLY: if (video_rev.last) begin
					consumed <= consumed + 1'b1;
					state <= IDLE;
					if (last_write && !cancel) begin
						done <= 1;
						busy <= 0;
						pending <= 1;
					end
				end
				default: state <= IDLE;
			endcase
			if (response_error || bad_request) begin
				state <= IDLE;
				busy <= 0;
				failed <= 1;
				fault <= 1;
				cancelling <= 0;
			end
		end
	end
	assign scaler_fwd.FB_EN = shown;
	// Little-endian XRGB8888 stores B, G, R, X in increasing byte order.
	assign scaler_fwd.FB_FORMAT = 5'b10110;
	assign scaler_fwd.FB_WIDTH = show_wide ? 12'd1024 : 12'd640;
	assign scaler_fwd.FB_HEIGHT = show_wide ? 12'd768 : 12'd480;
	assign scaler_fwd.FB_BASE = front ? FB1_BASE : FB0_BASE;
	assign scaler_fwd.FB_STRIDE = show_wide ? 14'd4096 : 14'd2560;
	assign scaler_fwd.FB_FORCE_BLANK = !shown;
endmodule
