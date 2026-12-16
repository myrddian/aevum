// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

	// CP supplies clipped addresses and a safe traversal direction. Visit
	// both sides in that order, mirroring the lanes for a backwards COPY.
	wire packed_copy = (op == 3 || op == 4 || (op == 5 && mode != 0)) && head[8:3] == 0;
	wire [2:0] src_lane = sa[2:0] ^ {3{reverse_order}};
	wire [2:0] dst_lane = da[2:0] ^ {3{reverse_order}};
	(* ramstyle="MLAB, no_rw_check" *) logic [63:0] sector [0:15], destination [0:15];
	logic [63:0] old_word;
	logic [16:0] dest_tag;
	logic dest_valid, fetch_dest;
	logic [63:0] current_word, copy_word;
	logic [63:8] previous_bytes;
	logic [16:0] fetched;
	logic loaded, prime;
	logic [2:0] prefix;
	wire [63:0] ordered, copy_data;
	wire [7:0] edges, allowed, visible;
	logic [7:0] copy_mask;
	wire fetch = state == COPY_REQUEST;
	wire [20:0] fetch_index = fetch_dest ? row_beat : sa[23:3];
	wire need_dest = mode != 0 && !(dest_valid && dest_tag == row_beat[20:4]);
	// Only registered state, lanes and payload drive a write request.
	wire emit_word = state == COPY_SEND;

	// A destination beat takes prefix bytes from the previous source word
	// and 8-prefix from the next. A masked tail can need only the former.
	wire [119:0] joined = {ordered,previous_bytes} >> {~prefix,3'd0};
	wire tail_only = !prime && last_lane < {10'd0,prefix};
	genvar i;
	generate for (i=0;i<8;i=i+1) begin : lanes
		assign ordered[8*i+:8] = reverse_order ? current_word[8*(7-i)+:8] : current_word[8*i+:8];
		assign edges[i] = begin_mask[i] && end_mask[i];
		assign visible[i] = reverse_order ? edges[7-i] : edges[i];
		assign copy_data[8*i+:8] = reverse_order ? joined[8*(7-i)+:8] : joined[8*i+:8];
		assign allowed[i] = copy_mask[i] && (op != 4 || copy_word[8*i+:8] != colour);
	end endgenerate

	// Source and logic operand have separate command-local sectors. Each
	// destination byte is visited once, so its original value stays valid
	// for this operation. Replacement never requests a destination read.
	// Stage the complete return beat at the bus boundary. The RAM write
	// ports never sample the HPS return pins directly.
	(* preserve *) logic [63:0] incoming_data;
	logic [3:0] incoming_index;
	logic incoming_valid, incoming_dest;
	always_ff @(posedge clk) begin
		incoming_valid <= !reset && state == COPY_RECEIVE && transfer_rev.give;
		incoming_dest <= fetch_dest;
		incoming_index <= beat;
		incoming_data <= read_data_fwd.data;
		if (incoming_valid) begin
			if (incoming_dest) destination[incoming_index] <= incoming_data;
			else sector[incoming_index] <= incoming_data;
		end
		old_word <= destination[row_beat[3:0]];
		current_word <= sector[sa[6:3]];
	end

	task automatic advance_copy;
		if (last_lane < 8) begin
			y <= reverse_order ? y-12'd1 : y+12'd1;
			state <= y == (reverse_order ? 12'd0 : max_y) ? FINISH : COORD;
		end else begin
			row_beat <= reverse_order ? row_beat-21'd1 : row_beat+21'd1;
			last_lane <= last_lane-13'd8;
			begin_mask <= 8'hff;
			state <= COPY_LOOK;
		end
	endtask

	task automatic fetch_sector;
		case (state)
			COPY_REQUEST: if (transfer_rev.take) begin
				beat <= 0;
				state <= COPY_RECEIVE;
			end
			COPY_RECEIVE: begin
				if (transfer_rev.give) beat <= beat+4'd1;
				if (transfer_rev.last) state <= transfer_rev.fault ? FAIL : COPY_BUFFER;
			end
			// Commit the last staged beat before either RAM is sampled.
			COPY_BUFFER: if (fetch_dest) begin
				dest_valid <= 1;
				dest_tag <= row_beat[20:4];
				state <= COPY_DEST;
			end else begin
				loaded <= 1;
				fetched <= sa[23:7];
				state <= COPY_LOOK;
			end
			default: state <= FAIL;
		endcase
	endtask

	task automatic copy_rows;
		case (state)
			COPY_ROW: begin
				row_beat <= da[23:3];
				last_lane <= {1'b0,max_x} + {10'd0,dst_lane};
				begin_mask <= 8'hff << dst_lane;
				prefix <= dst_lane - src_lane;
				prime <= src_lane > dst_lane;
				state <= COPY_LOOK;
			end
			COPY_LOOK: begin
				copy_mask <= visible;
				fetch_dest <= 0;
				if (op == 5) begin
					copy_word <= {8{colour}};
					state <= COPY_CHECK;
				end else state <= tail_only || (loaded && fetched == sa[23:7]) ?
					COPY_ALIGN : COPY_REQUEST;
			end
			COPY_ALIGN: begin
				previous_bytes <= ordered[63:8];
				copy_word <= copy_data;
				sa[23:3] <= reverse_order ? sa[23:3]-21'd1 : sa[23:3]+21'd1;
				prime <= 0;
				state <= prime ? COPY_LOOK : (op == 4 || mode != 0) ? COPY_CHECK : COPY_SEND;
			end
			// A zero byte enable means a read on the fabric. Skip a
			// completely transparent beat without making a request.
			COPY_CHECK: begin
				copy_mask <= allowed;
				if (!(|allowed)) advance_copy();
				else if (need_dest) begin
					fetch_dest <= 1;
					state <= COPY_REQUEST;
				end else state <= mode == 0 ? COPY_SEND : COPY_LOGIC;
			end
			COPY_DEST: state <= COPY_LOGIC;
			COPY_LOGIC: begin
				case (mode)
					1: copy_word <= old_word ^ copy_word;
					2: copy_word <= old_word & copy_word;
					default: copy_word <= old_word | copy_word;
				endcase
				state <= COPY_SEND;
			end
			COPY_SEND: if (transfer_rev.take) state <= COPY_ACK;
			COPY_ACK: if (transfer_rev.last) begin
				if (transfer_rev.fault) state <= FAIL;
				else advance_copy();
			end
			default: state <= FAIL;
		endcase
	endtask
