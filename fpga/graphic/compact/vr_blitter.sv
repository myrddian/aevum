// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module vr_blitter (
	`include "blitter_ports.svh"
);
	// The CP has already checked surfaces and clipped rectangles. LINE retains signed endpoints.
	typedef enum logic [4:0] {PACK,INIT,COORD,ADDRESS,READ_SRC,READ_DST,WRITE_REQ,
		WAIT_MEM,NEXT_PIXEL,FINISH,FAIL,ABORTED,
		ROW_START,ROW_STREAM,ROW_DRAIN,COPY_ROW,COPY_LOOK,COPY_REQUEST,
		COPY_RECEIVE,COPY_ALIGN,COPY_SEND,COPY_ACK,COPY_DEST,COPY_CHECK,COPY_LOGIC,COPY_BUFFER} state_t;
	state_t state, access_type;
	logic [2:0] word_no;
	logic [31:0] head, first, source_pitch;
	logic [23:0] dest, dest_pitch;
	logic [11:0] max_x,max_y,x,y;
	logic signed [15:0] lx,ly;
	logic signed [18:0] err;
	logic [23:0] srow,drow,sa,da;
	logic [7:0] pixel,result;
	logic [3:0] beat;
	logic [7:0] saved;
	wire [31:0] w=issue_fwd.payload[31:0];
	wire [2:0] op=head[2:0];
	wire line_op=op==7;
	wire reverse_order=head[31];
	wire [7:0] colour=head[18:11];
	wire [1:0] mode=head[10:9];
	wire [12:0] bit_pos={1'b0,x}+{10'd0,head[30:28]};
	wire signed [16:0] delta_x=$signed({source_pitch[15],source_pitch[15:0]})-$signed({first[15],first[15:0]});
	wire signed [16:0] delta_y=$signed({source_pitch[31],source_pitch[31:16]})-$signed({first[31],first[31:16]});
	wire [15:0] dx=delta_x[16] ? -delta_x[15:0] : delta_x[15:0];
	wire [15:0] dy=delta_y[16] ? -delta_y[15:0] : delta_y[15:0];
	wire major_x=dx>=dy;
	wire [15:0] major=major_x ? dx : dy;
	wire [15:0] minor=major_x ? dy : dx;
	wire signed [18:0] accumulated=err+$signed({2'd0,minor,1'b0});
	wire minor_step=accumulated>0 || (accumulated==0 && !(major_x ? delta_y[16] : delta_x[16]));
	wire inside_line=!lx[15] && !ly[15] && lx[14:0]<={3'b0,max_x} && ly[14:0]<={3'b0,max_y};
	wire req=state==READ_SRC || state==READ_DST || state==WRITE_REQ;
	wire reading_src=(state==WAIT_MEM ? access_type : state)==READ_SRC;
	wire [2:0] space=reading_src ? head[5:3] : head[8:6];
	wire [23:0] addr=reading_src ? sa : da;
	wire [3:0] be=state==WRITE_REQ ? 4'd1<<addr[1:0] : 4'd0;
	wire local_ram=space!=0;
	wire take=local_ram ? local_copy_rev.ready : transfer_rev.take;
	wire terminal=local_ram ? local_copy_rev.done : transfer_rev.last;
	wire fault=local_ram ? local_copy_rev.fault : transfer_rev.fault;
	wire selected=transfer_rev.give && beat==addr[6:3];
	wire [7:0] returned=read_data_fwd.data[{addr[2:0],3'b0}+:8];
	wire [7:0] value=local_ram ? local_copy_rev.data[{addr[1:0],3'b0}+:8] :
					 selected ? returned : saved;
	wire one_bit=value[~bit_pos[2:0]];
	wire [7:0] expanded=op!=6 ? value : one_bit ? colour : head[26:19];
	wire [7:0] fill_value=(op==5 || line_op) ? colour : pixel;
	assign copy_fwd.ready=!reset && state==PACK;
	assign copy_fwd.done=!reset && (state==FINISH || state==FAIL);
	assign copy_fwd.fault=!reset && state==FAIL;
	// Only the CP's internal ENDB packet can select op 1. A replacement
	// FILL shares the aligned writer but never requests a scratch word.
	wire band = op == 1;
	wire bulk = band || (op == 5 && mode == 0);
	logic [23:0] row_base;
	logic [20:0] row_beat;
	logic [13:0] source_word;
	logic [12:0] last_lane;
	logic [7:0] begin_mask;
	// Scratch replies fill one word per edge. The 64-bit fabric accepts
	// one beat every two edges at best. Hold an extra pair across stalls.
	logic [31:0] queue [0:3];
	logic pair_index;
	logic [1:0] tail;
	logic [2:0] occupancy;
	logic [9:0] last_word;
	logic read_end, reading, writing, read_held, write_held;
	logic [23:0] carry;
	wire [63:0] front = pair_index ? {queue[3],queue[2]} : {queue[1],queue[0]};
	wire [87:0] aligned = {front,carry} >> {~row_base[1:0],3'd0};
	wire [7:0] end_mask = last_lane < 8 ? 8'hff >> ~last_lane[2:0] : 8'hff;
	wire [7:0] pixel_mask = state == WRITE_REQ ? 8'd1 << addr[2:0] : 8'd0;
	wire read_reply = reading && local_copy_rev.done;
	wire write_reply = writing && transfer_rev.last;
	wire read_error = read_reply && local_copy_rev.fault;
	wire row_fault = read_error || (write_reply && transfer_rev.fault);
	wire full = occupancy[2] || (reading && occupancy == 3);
	// Register eligibility alongside the FIFO count to keep queue arithmetic
	// off the DDR arbitration path. A last partial beat may use only carry.
	logic ready_beat;
	wire [2:0] next_count = send && last_lane < 8 ? 3'd0 :
		occupancy + {2'd0,read_reply} - (send ? 3'd2 : 3'd0);
	// Scratch grants the next word only on or after its prior reply.
	// Keep valid independent of the reverse bus, even under a late reply.
	wire prefetch = state == ROW_STREAM && band && !read_end && !full;
	wire offer = state == ROW_STREAM && !writing && ready_beat;
	wire source_valid = prefetch || read_held;
	wire beat_valid = offer || write_held;
	wire pull = source_valid && local_copy_rev.ready;
	wire send = beat_valid && transfer_rev.take;

	`include "blitter_copy.svh"

	assign local_copy_fwd.valid = bulk ? source_valid : req && local_ram;
	assign local_copy_fwd.space = (bulk ? head[4:3] : space[1:0]) - 2'd1;
	assign local_copy_fwd.word_index = bulk ? source_word : addr[15:2];
	assign local_copy_fwd.be = bulk ? 4'd0 : be;
	assign local_copy_fwd.data = {4{result}};
	assign transfer_fwd.valid = fetch || emit_word || (bulk ? beat_valid : req && !local_ram);
	assign transfer_fwd.beat_index = fetch ? fetch_index : (bulk || emit_word) ? row_beat : addr[23:3];
	assign transfer_fwd.be = emit_word ? copy_mask : bulk ? begin_mask & end_mask : pixel_mask;
	assign transfer_fwd.data = emit_word ? copy_word :
		bulk ? (band ? aligned[63:0] : {8{colour}}) : {8{result}};

	// A request stalled at the time of a fault still owns its bus offer.
	// Keep its payload stable and drain that transaction before failing.
	// Assertion cancels both held offers immediately. No reset gate
	// between the offer registers and the fabric priority encoder.
	always_ff @(posedge clk or posedge reset) begin
		if (reset) begin
			reading <= 0;
			writing <= 0;
			read_held <= 0;
			write_held <= 0;
		end else begin
			if (pull || read_reply) reading <= pull;
			if (send || write_reply) writing <= send;
			read_held <= source_valid && !pull;
			write_held <= beat_valid && !send;
		end
	end

	// Each row begins with zero to seven disabled lanes. One unused FIFO
	// word covers four lanes. The carry covers the remaining byte offset.
	// Only complete 32-bit source words are read, including the final word.
	always_ff @(posedge clk) begin
		if (state == ROW_START) begin
			last_word <= max_x[11:2];
			read_end <= 0;
			pair_index <= 0;
			tail <= {1'b0,row_base[2]};
			occupancy <= {2'd0,row_base[2]};
			ready_beat <= !band;
			carry <= 0;
		end else if (state == ROW_STREAM && band) begin
			if (pull) begin
				last_word <= last_word - 1'b1;
				read_end <= last_word == 0;
			end
			if (read_reply && !read_error) begin
				queue[tail] <= local_copy_rev.data;
				tail <= tail + 1'b1;
			end
			if (send) begin
				carry <= front[63:40];
				pair_index <= !pair_index;
			end
			occupancy <= next_count;
			ready_beat <= |next_count[2:1] || (read_end && (!reading || read_reply));
		end
	end

	task automatic write_rows;
		case (state)
			ROW_START: begin
				row_beat <= row_base[23:3];
				last_lane <= {1'b0,max_x} + {10'd0,row_base[2:0]};
				begin_mask <= 8'hff << row_base[2:0];
				state <= ROW_STREAM;
			end
			ROW_STREAM: begin
				if (pull) source_word <= source_word + 1'b1;
				if (row_fault) state <= ROW_DRAIN;
				else if (write_reply) begin
					if (last_lane < 8) begin
						row_base <= row_base + dest_pitch;
						y <= y + 1'b1;
						state <= y == max_y ? FINISH : ROW_START;
					end else begin
						row_beat <= row_beat + 1'b1;
						begin_mask <= 8'hff;
						last_lane <= last_lane - 13'd8;
					end
				end
			end
			ROW_DRAIN: if (!reading && !writing && !read_held && !write_held)
				state <= FAIL;
			default: state <= FAIL;
		endcase
	endtask

	// PACK issues no memory requests. Clear it together with held offers.
	always_ff @(posedge clk or posedge reset) begin
		if (reset) begin
			word_no<=0;
			state<=PACK;
		end else case(state)
			PACK: if (issue_fwd.valid && issue_fwd.op==3) begin
				word_no<=word_no+3'd1;
				case(word_no)
					0: head<=w;
					1: first<=w;
					2: dest<=w[23:0];
					3: source_pitch<=w;
					4: dest_pitch<=w[23:0];
					default: begin
						max_x<=w[11:0]; max_y<=w[23:12];
						word_no<=0;
						state<=INIT;
					end
				endcase
			end
			INIT: begin
				lx<=first[15:0]; ly<=first[31:16];
				err<=-$signed({3'b0,major});
				x<=reverse_order ? max_x : 0;
				y <= !bulk && reverse_order ? max_y : 0;
				row_base <= dest;
				source_word <= 0;
				loaded <= 0;
				dest_valid <= 0;
				state <= bulk ? ROW_START : COORD;
			end
			ROW_START,ROW_STREAM,ROW_DRAIN: write_rows();
			COPY_REQUEST,COPY_RECEIVE,COPY_BUFFER: fetch_sector();
			COPY_ROW,COPY_LOOK,COPY_ALIGN,COPY_SEND,
			COPY_ACK,COPY_DEST,COPY_CHECK,COPY_LOGIC: copy_rows();
			COORD: begin
				srow<=source_pitch[23:0]*y;
				drow<=dest_pitch*{12'd0,(line_op ? ly[11:0] : y)};
				state<=line_op && !inside_line ? NEXT_PIXEL : ADDRESS;
			end
			ADDRESS: begin
				sa<=first[23:0]+srow+(op==6 ? {14'b0,bit_pos[12:3]} : {12'b0,x});
				da<=dest+drow+{12'b0,(line_op ? lx[11:0] : x)};
				result<=colour;
				if (packed_copy) state<=COPY_ROW;
				else if (line_op || op==5)
					state<=mode==0 ? WRITE_REQ : READ_DST;
				else
					state<=READ_SRC;
			end
			READ_SRC,READ_DST,WRITE_REQ: if (take) begin
				access_type<=state;
				beat<=0;
				state<=WAIT_MEM;
			end
			WAIT_MEM: begin
				if (!local_ram && transfer_rev.give) begin
					if (selected) saved<=returned;
					beat<=beat+4'd1;
				end
				if (terminal) begin
					if (fault) state<=FAIL;
					else if (access_type==WRITE_REQ) state<=NEXT_PIXEL;
					else if (access_type==READ_SRC) begin
						pixel<=expanded; result<=expanded;
						if ((op==4 && value==colour) || (op==6 && head[27] && !one_bit))
							state<=NEXT_PIXEL;
						else state<=mode==0 ? WRITE_REQ : READ_DST;
					end else begin
						case(mode)
							1: result<=value^fill_value;
							2: result<=value&fill_value;
							default: result<=value|fill_value;
						endcase
						state<=WRITE_REQ;
					end
				end
			end
			NEXT_PIXEL: begin
				state<=COORD;
				if (line_op) begin
					if ({ly,lx}==source_pitch) state<=FINISH;
					if (major_x || minor_step) lx<=lx+(delta_x[16] ? -16'sd1 : 16'sd1);
					if (!major_x || minor_step) ly<=ly+(delta_y[16] ? -16'sd1 : 16'sd1);
					err<=minor_step ? accumulated-$signed({2'd0,major,1'b0}) : accumulated;
				end else if (x==(reverse_order ? 12'd0 : max_x)) begin
					x<=reverse_order ? max_x : 0;
					if(y==(reverse_order ? 12'd0 : max_y)) state<=FINISH;
					else y<=reverse_order ? y-12'd1 : y+12'd1;
				end else x<=reverse_order ? x-12'd1 : x+12'd1;
			end
			FAIL,ABORTED: state<=ABORTED;
			default: state<=PACK;
		endcase
	end
endmodule
