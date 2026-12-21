// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Twelve PCM voices, one host/scan port, one memory transaction at a time.
module gus12 (
	input logic signed [21:0] synth_l, synth_r, synth_send,
	input logic clk, reset, request, write,
	input logic [11:0] offset,
	input logic [31:0] data,
	output logic ready, error,
	output logic [31:0] rdata,
	output logic irq,
	output wire tick,
	output logic signed [15:0] left, right,
	output wire valid, store,
	output wire [19:0] word_addr,
	output wire [31:0] wdata,
	input logic done,
	input logic [31:0] q
);
	typedef struct packed {
		// Absolute point indices. END is inclusive. POS is the live CURRENT.
		logic [21:0] first, last, pos;
		logic [21:0] next_first, next_last, next_pos;
		logic [1:0] swap;
		logic [6:0] mode;
		logic reverse;
		logic [31:0] ramp;
		logic [7:0] divider;
		logic [4:0] rctl;
		logic [15:0] frac;
		logic [19:0] rate;
		logic [7:0] volume, pan;
	} voice_t;
	typedef enum logic [3:0] {IDLE, PORT, FETCH, LOAD, POINT, SECOND, STEP, SPAN, REBASE, NEXT, SLOT, FINISH, MIX} state_t;
	state_t state;
	(* ramstyle = "M10K, no_rw_check" *) voice_t rows [0:11];
	voice_t fetched, row, edited, stepped;
	logic [11:0] initialized, status, ramp_status;
	logic [3:0] index;
	logic [19:0] cursor;
	logic [15:0] master;
	logic [10:0] cutoff;
	logic [3:0] resonance;
	logic [2:0] mode;
	logic [18:0] phase;
	logic pending;
	wire [3:0] id = offset[9:6] - 4'd4;
	wire [3:0] regno = offset[5:2];
	wire channel = offset >= 12'h100 && offset < 12'h400;
	wire aligned = offset[1:0] == 0;
	logic host, resume_scan;
	wire take = request && !host && state != PORT && !reset;
	wire idle_slot = state == IDLE && !tick && !pending;
	// A register request coincident with a launch can take the unused
	// table read port. SLOT retires the write before voice zero is read.
	wire table_slot = state == IDLE || state == POINT || state == SECOND || state == NEXT ||
	                  state == FINISH || state == MIX;
	wire dispatch = take && aligned && channel && table_slot;
	wire ram_access = take && offset == 4 && (idle_slot || (state == NEXT && index != 11));
	wire start = state == IDLE && (tick || pending);
	wire [3:0] row_id = host ? id : index;
	assign row = initialized[row_id] ? fetched : '0;
	assign tick = !reset && phase >= 19'd319559;

	// Eight points minimum for a loop. A lead-in may start below FIRST.
	wire [22:0] minimum_last = {1'b0,row.first} + 23'd7;
	wire invalid_play = row.pos > row.last ||
	                    (data[1] && (row.last[21] || row.first[21])) ||
	                    (data[6] && {1'b0,row.last} < minimum_last);

	// Queued looping instruments enter at or before their loop start.
	// Atomically arm after programming all three pointers, or queue silence.
	wire [22:0] queued_min = {1'b0,row.next_first} + 23'd7;
	wire invalid_queue = row.next_pos > row.next_last ||
	                     (row.mode[1] && (row.next_first[21] || row.next_last[21])) ||
	                     (data == 2 && (row.next_pos > row.next_first ||
	                                    {1'b0,row.next_last} < queued_min));

	// CPU owns an entire table slot. No CPU payload is forwarded to the mixer.
	logic bad_field;
	always_comb begin
		case (regno)
			0,1,2: bad_field = row.mode[0] || data >= 32'h400000;
			4: bad_field = data > 32'h80000;
			5,6: bad_field = data > 255;
			7: bad_field = data > 127 || (data[0] && invalid_play);
			9: bad_field = 0;
			10: bad_field = data > 31 || (data[0] && (row.ramp[7:0] >= row.ramp[15:8] ||
			                row.ramp[23:16] == 0));
			12,13,14: bad_field = row.swap != 0 || data >= 32'h400000;
			15: bad_field = data > 3 || (data != 0 && !row.mode[0]) ||
			                ((data == 1 || data == 2) && invalid_queue);
			default: bad_field = 1;
		endcase
		edited = row;
		case (regno)
			0: edited.first = data[21:0];
			1: edited.last = data[21:0];
			2: begin
				edited.pos = data[21:0];
				edited.frac = 0;
				edited.reverse = 0;
			end
			4: edited.rate = data[19:0];
			5: begin
				edited.volume = data[7:0];
				edited.rctl[0] = 0;
			end
			6: edited.pan = data[7:0];
			7: begin
				edited.mode = data[6:0];
				edited.swap = 0;
				if (data[0]) begin
					edited.reverse = 0;
					edited.frac = 0;
				end
			end
			9: begin
				edited.ramp = data;
				edited.rctl[0] = 0;
			end
			10: begin
				edited.rctl = data[4:0];
				edited.divider = row.ramp[31:24];
				if (data[0]) edited.volume = data[1] ? row.ramp[15:8] : row.ramp[7:0];
			end
			12: edited.next_first = data[21:0];
			13: edited.next_last = data[21:0];
			14: edited.next_pos = data[21:0];
			15: edited.swap = data[1:0];
			default: ;
		endcase
	end

	always_comb begin
		ready = 0;
		error = 0;
		rdata = 0;
		// Decode the stored value independently of transaction acceptance.
		if (!host && state != PORT && !(aligned && channel) && offset != 4) begin
			ready = take;
			case (offset)
				0: begin
					rdata[21:2] = cursor;
					error = write && (data >= 32'h400000 || data[1:0] != 0);
				end
				8: rdata[15:0] = master;
				12: rdata[11:0] = status;
				16: begin
					rdata[10:0] = cutoff;
					error = write && data > 2047;
				end
				20: begin
					rdata[3:0] = resonance;
					error = write && data > 15;
				end
				24: begin
					rdata[2:0] = mode;
					error = write && data > 7;
				end
				28: rdata[11:0] = ramp_status;
				default: error = 1;
			endcase
		end else if (host) begin
			ready = !reset;
			error = write && bad_field;
			case (regno)
				0: rdata[21:0] = row.first;
				1: rdata[21:0] = row.last;
				2,8: rdata[21:0] = row.pos;
				3: error = 1;
				4: rdata[19:0] = row.rate;
				5: rdata[7:0] = row.volume;
				6: rdata[7:0] = row.pan;
				7: rdata[6:0] = row.mode;
				9: rdata = row.ramp;
				10: rdata[4:0] = row.rctl;
				11: rdata[16:0] = {row.reverse,row.frac};
				12: rdata[21:0] = row.next_first;
				13: rdata[21:0] = row.next_last;
				14: rdata[21:0] = row.next_pos;
				15: rdata[1:0] = row.swap;
				default: ;
			endcase
		end else if (state == PORT) begin
			ready = done && !reset;
			rdata = q;
		end
		if (!ready) error = 0;
	end

	// Playback considers only the selected RAM row.
// Coordinates are absolute sample indices with 16 fractional bits. A
// single 23-bit integer adder is reused for advance, distance from the
// endpoint, destination span and relocation. The last two operations
// are needed only on a boundary crossing.
wire looped = row.mode[6];
wire ping = looped && row.mode[5];
wire queued = row.swap != 0;
wire replacement = row.swap == 1 || row.swap == 2;
wire next_loop = queued ? row.swap == 2 : looped;
wire [21:0] dest_start = replacement ? row.next_pos : row.first;
wire [21:0] dest_end = replacement ? row.next_last : row.last;
wire [21:0] neighbour_index = row.pos < row.last ? row.pos + 22'd1 :
							  queued ? (replacement ? row.next_pos : row.last) :
							  looped && !ping ? row.first : row.last;

logic [22:0] cursor_int;
logic [15:0] cursor_frac;
logic [3:0] excess;
logic backward, keep_playing;
wire [16:0] frac_sum = {1'b0,row.frac} +
						{1'b0,row.rate[15:0] ^ {16{row.reverse}}} + {16'd0,row.reverse};
wire whole = cursor_frac == 0;
logic [22:0] lhs, rhs;
logic increment;
wire [22:0] result = lhs + rhs + {22'd0,increment};
always_comb begin
	lhs = {1'b0,row.pos};
	rhs = {19'd0,row.rate[19:16]} ^ {23{row.reverse}};
	increment = frac_sum[16];
	case (state)
		STEP: begin
			// Reverse uses floor(FIRST - advanced). Forward uses
			// floor(advanced - LAST) for reflection, one less for wrap.
			lhs = cursor_int ^ {23{row.reverse}};
			rhs = row.reverse ? {1'b0,row.first} : ~{1'b0,row.last};
			increment = row.reverse ? whole : ping;
		end
		SPAN: begin
			lhs = {1'b0,dest_end};
			rhs = ~{1'b0,dest_start};
			increment = 1;
		end
		REBASE: begin
			lhs = {1'b0,backward ? dest_end : dest_start};
			rhs = {19'd0,excess} ^ {23{backward}};
			increment = backward && whole;
		end
		default: ;
	endcase
end

// The signed STEP result is between -4194304 and +8, including a
// reverse transition through zero. A legal loop spans at least seven
// intervals so only one additional reflection can occur.
wire crossed = !result[22] && row.rate != 0;
wire reflect = next_loop && row.mode[5];
wire twice = reflect && {19'd0,excess} >= result;
wire retire = (state == STEP && !crossed) || state == REBASE;
wire end_event = state == REBASE && row.mode[2];
always_ff @(posedge clk) begin
	case (state)
		LOAD: begin
			cursor_int <= result;
			cursor_frac <= frac_sum[15:0];
		end
		STEP: excess <= result[3:0];
		SPAN: begin
			backward <= reflect && ((!queued && !row.reverse) ^ twice);
			keep_playing <= next_loop || (row.swap == 1 && {19'd0,excess} <= result);
			if (twice) excess <= excess - result[3:0];
		end
		default: ;
	endcase
end

// Current audio uses the gain and position captured before retirement.
wire [7:0] delta = row.ramp[23:16];
wire downward = row.rctl[1];
wire [7:0] bottom = row.ramp[7:0];
wire [7:0] top_gain = row.ramp[15:8];
wire [7:0] limit_gain = downward ? bottom : top_gain;
wire [8:0] gain_sum = {1'b0,row.volume} + ({1'b0,delta} ^ {9{downward}}) + {8'd0,downward};
wire at_limit = row.volume == limit_gain;
wire clipped = gain_sum[8] || (downward ? gain_sum[7:0] <= bottom : gain_sum[7:0] >= top_gain);
wire ramp_due = row.rctl[0] && row.divider == 0;
wire ramp_limit = ramp_due && clipped && !at_limit;
wire ramp_event = retire && ramp_limit && row.rctl[4];
wire [7:0] gain_next = at_limit ? (downward ? top_gain : bottom) :
						clipped ? limit_gain : gain_sum[7:0];

always_comb begin
	stepped = row;
	if (row.rctl[0]) begin
		stepped.divider = ramp_due ? row.ramp[31:24] : row.divider - 8'd1;
		if (ramp_due) stepped.volume = gain_next;
		if (ramp_limit) begin
			if (!row.rctl[2]) stepped.rctl[0] = 0;
			else if (row.rctl[3]) stepped.rctl[1] = !downward;
		end
	end
	stepped.pos = cursor_int[21:0];
	stepped.frac = cursor_frac;
	if (state == REBASE) begin
		stepped.reverse = backward;
		stepped.mode[0] = keep_playing;
		stepped.mode[6] = next_loop;
		stepped.swap = 0;
		if (replacement) begin
			stepped.first = row.next_first;
			stepped.last = row.next_last;
		end
		stepped.pos = keep_playing ? result[21:0] : dest_end;
		stepped.frac = keep_playing ? ((row.reverse ^ backward) ? -cursor_frac : cursor_frac) : 16'd0;
	end
end

function automatic logic [15:0] unpack_point(input logic [31:0] word_value,
											  input logic [1:0] part, input logic is_wide);
	logic [15:0] halfword;
	logic [7:0] octet;
	halfword = part[1] ? word_value[31:16] : word_value[15:0];
	octet = part[0] ? halfword[15:8] : halfword[7:0];
	return is_wide ? halfword : {octet,8'd0};
endfunction

	wire commit = host && write && !bad_field;
	always_ff @(posedge clk) begin
		host <= dispatch;
		if (dispatch || state == FETCH) fetched <= rows[dispatch ? id : index];
		if (commit || retire) rows[row_id] <= commit ? edited : stepped;
		if (reset) initialized <= 0;
		else if (commit) initialized[id] <= 1;
	end

	logic [21:0] address, other_addr;
	logic [15:0] saved_point, fraction;
	logic [7:0] volume, pan;
	logic wide, filtered;
	wire [15:0] pcm = unpack_point(q,address[1:0],wide);
	logic [15:0] frame_master;
	logic [10:0] frame_cutoff;
	logic [3:0] frame_resonance;
	logic [2:0] frame_mode;
	always_ff @(posedge clk) begin
		if (start) begin
			frame_master <= master;
			frame_cutoff <= cutoff;
			frame_resonance <= resonance;
			frame_mode <= mode;
		end
		if (state == LOAD) begin
			address <= row.pos << row.mode[1];
			wide <= row.mode[1];
			filtered <= row.mode[3];
			volume <= row.volume;
			pan <= row.pan;
		end
		if (state == STEP) begin
			fraction <= row.mode[4] ? row.frac : 16'd0;
			other_addr <= neighbour_index << row.mode[1];
		end
		if (state == POINT && done) saved_point <= pcm;
		if (ram_access) resume_scan <= state == NEXT;
	end
	assign valid = !reset && (state == PORT || state == POINT || state == SECOND);
	assign store = state == PORT && write;
	assign word_addr = state == PORT ? cursor : state == SECOND ? other_addr[21:2] : address[21:2];
	assign wdata = data;
	wire signed [15:0] neighbour = unpack_point(q,other_addr[1:0],wide);
	wire extra = fraction != 0 && other_addr[21:2] != address[21:2];
	wire feed = done && (state == SECOND || (state == POINT && !extra));
	wire signed [15:0] mixed_l, mixed_r;
	wire busy;
	gus_mix mixer (.synth_l,.synth_r,.synth_send,.clk, .reset, .start, .feed,
		.finish(state == FINISH && !busy), .point(state == SECOND ? saved_point : pcm),
		.neighbour, .fraction, .volume, .pan, .filtered,
		.master(frame_master), .cutoff(frame_cutoff), .resonance(frame_resonance), .mode(frame_mode),
		.busy, .left(mixed_l), .right(mixed_r));

	always_ff @(posedge clk) begin
		if (reset) begin
			phase <= 0;
			pending <= 0;
			left <= 0;
			right <= 0;
			irq <= 0;
			status <= 0;
			ramp_status <= 0;
			master <= 16'hffff;
			cursor <= 0;
			cutoff <= 0;
			resonance <= 0;
			mode <= 0;
		end else begin
			phase <= tick ? phase - 19'd319559 : phase + 19'd441;
			if (start) pending <= 0;
			else if (tick) pending <= 1;
			if (tick) begin
				left <= mixed_l;
				right <= mixed_r;
			end
			irq <= end_event || ramp_event;
			if (state == PORT && done) cursor <= cursor + 20'd1;
			if (take && ready && write && !error) case (offset)
				0: cursor <= data[21:2];
				8: master <= data[15:0];
				12: status <= status & ~data[11:0];
				16: cutoff <= data[10:0];
				20: resonance <= data[3:0];
				24: mode <= data[2:0];
				28: ramp_status <= ramp_status & ~data[11:0];
				default: ;
			endcase
			if (end_event) status[index] <= 1;
			if (ramp_event) ramp_status[index] <= 1;
		end
	end

	always_ff @(posedge clk) begin
		if (reset) begin
			state <= IDLE;
			index <= 0;
		end else case (state)
			IDLE: if (start) begin
				index <= 0;
				state <= dispatch ? SLOT : FETCH;
			end else if (ram_access) state <= PORT;
			PORT: if (done) state <= resume_scan ? FETCH : IDLE;
			FETCH: state <= LOAD;
			LOAD: state <= row.mode[0] ? STEP : NEXT;
			STEP: state <= crossed ? SPAN : POINT;
			SPAN: state <= REBASE;
			REBASE: state <= POINT;
			POINT: if (done) state <= extra ? SECOND : NEXT;
			SECOND: if (done) state <= NEXT;
			NEXT: if (index == 11) state <= FINISH;
				else begin
					index <= index + 4'd1;
					state <= ram_access ? PORT : dispatch ? SLOT : FETCH;
				end
			SLOT: state <= FETCH;
			FINISH: if (!busy) state <= MIX;
			MIX: if (!busy) state <= IDLE;
			default: state <= IDLE;
		endcase
	end
	// synthesis translate_off
	always @(posedge clk) if (!reset) begin
		if (host && (state == FETCH || state == LOAD || state == STEP || state == SPAN || state == REBASE))
			$fatal(1,"host and scanner collision");
		if (tick && (pending || (state != IDLE && !(state == PORT && !resume_scan))))
			$fatal(1,"audio deadline missed");
		if (feed && busy) $fatal(1,"mixer occupied");
	end
	// synthesis translate_on
endmodule
