// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module cp_walk (
	input logic clk, reset, launch, metadata, job,
	output wire [33:0] events,
	input logic front,
	output logic [12:0] address,
	input logic [31:0] q,
	output logic done, failed,
	output logic [3:0] reason,
	output logic [9:0] index,
	output logic cfg_valid,
	output logic [8:0] cfg_addr,
	output logic [31:0] cfg_data,
	input logic cfg_ready,
	output logic group_valid,
	output logic [7:0] group_x,
	output logic [11:0] group_y,
	output logic [3:0] group_mask,
	output logic [13:0] group_word,
	output logic [3:0] last_pc,
	input logic group_ready, group_done, group_error,
	output logic row_valid, row_managed,
	output logic [23:0] row_addr,
	input logic row_ready, row_done, row_error,
	input logic [31:0] row_data,
	output logic blit_valid,
	output logic [31:0] blit_data,
	input logic blit_ready, blit_done, blit_error
);
	`include "cp_decode.svh"
	localparam logic [3:0] ENGINE = 10;
	typedef enum logic [5:0] {IDLE, INIT, REQ, TAKE, NEXT_D, FRAME_CHECK, FRAME_PAIR,
		SURF_START,SURF_WAIT, FETCH, HEAD, ARG1, ARG2, EXECUTE, SKIP_READ, SKIP_TEST,
		ADVANCE, CONFIGURE, FINISH, FAULT, BARRIER, BAND_CHECK, BAND_PREP,
		DRAW_BOX, CLIP, CLIPPED, POS, ROW, ROW_REQ, ROW_WAIT, RESTORE, RESTORE_Q,
		GROUP, SPR_U, CHECK_INPUT, X_START, X_WAIT, SEND, ABORTED, LUT_REQ, LUT_WAIT} state_t;
	typedef enum logic [3:0] {FRAME,SURFACE,BIND,PROGRAM,UNIF,RTABLE,RTEX,
		BAND_TARGET,SPRITE,TRANSFER_DESC,SRC,DST,SKIP_BIT,LOOKUP} action_t;
	state_t state, resume;
	action_t action;
	logic fronts;
	logic [10:0] next_pc;
	logic [7:0] op;
	logic [15:0] imm;
	logic [31:0] arg0,arg1;
	logic [12:0] budget;
	logic [1:0] loops;
	logic [2:0] calls;
	logic [9:0] returns [0:3], loop_pc [0:1];
	logic [1:0] depths [0:3];
	logic [7:0] iterations [0:1];
	wire [1:0] top_call = calls[1:0]-1'b1;
	wire top_loop = !loops[0];
	wire [1:0] loop_base = calls == 0 ? 0 : depths[top_call];
	logic [11:0] desc_base;
	logic [8:0] n, final_n;
	logic [31:0] d0,d1,d2,d3;
	logic tail;
	logic [7:0] bindings [0:7];
	logic [7:0] tex8,tex4,maps,managed,inputs;
	logic [7:0] need_tex,need_four,need_map,need_numeric;
	logic [3:0] need_table,tables;
	logic program_set, skip_clear;
	logic [7:0] cursor_x, fill_color, high_input;
	logic [11:0] cursor_y;
	logic [2:0] fill_rd;
	logic constant_program, stored_low, wait_vram;
	logic [4:0] u;
	logic [31:0] shadow [0:31],shadow_q;
	logic [4:0] row_first;
	logic [3:0] row_count, ri;
	logic [12:0] row_limit;
	logic uniform_managed;
	logic [7:0] lut_index, lut_last;
	logic [23:0] row_base,row_pitch,row_product;
	wire row_enabled = row_count != 0 && {1'b0,cursor_y} < row_limit;
	wire bound = program_set && !(|(need_tex & ~(tex4|tex8))) &&
		!(|(need_numeric & ~(managed & tex8))) &&
		!(|(need_four & ~tex4)) && !(|(need_map & ~maps)) && !(|(need_table & ~tables));
	logic band_open, bank;
	logic [9:0] body_pc;
	logic [12:0] band_top, target_height;
	logic [10:0] band_height, target_width;
	logic [12:0] target_bytes;
	logic [1:0] result_format;
	logic populated, numerical, indexed_op;
	logic [1:0] repeat_depth;
	logic [7:0] repeat_pc [0:1];
	logic [31:0] pending_fetch;
	logic [24:0] bound_start [0:7], bound_end [0:7];
	logic [24:0] target_end, row_end;
	logic [3:0] check_slot;
	logic [23:0] band_base,band_stride,band_product;
	wire [13:0] next_top = {1'b0,band_top}+{3'd0,band_height};
	wire [12:0] bottom = next_top >= {1'b0,target_height} ? target_height : next_top[12:0];
	wire [12:0] visible_rows = bottom - band_top;
	wire [12:0] pitch = (target_bytes + 13'd3) & 13'h1ffc;
	logic [23:0] band_size;
	logic [31:0] sprite_words [0:9];
	logic signed [17:0] x0,y0,x1,y1;
	logic [12:0] w,h,left,right,upper,lower;
	logic [12:0] row_word;
	logic [2:0] beat;
	logic [31:0] band_word;
	wire [4:0] src_slot,dst_slot;
	wire [2:0] xs,xd;
	wire x_done,x_omit,x_read;
	wire [3:0] x_error;
	wire [31:0] x_word;
	localparam bit CHECK=0, SINGLE=1;
	// Only words 0, 1 and 5 carry frame metadata. Keep guest offsets stable.
	logic [31:0] pa, pb, flags;
	wire [47:0] pages = {pb[23:0],pa[23:0]};
	wire pair_valid = flags[0];
	wire group_ok,row_ok,blit_ok,quiet,pp_free,broken;
	wire [3:0] surf_code;
	wire surf_done;
	wire take = state == TAKE;
	wire store_band = op == ENDB;
	wire group_take = group_valid && group_ready;
	wire row_take = row_valid && row_ready;
	wire blit_take = blit_valid && blit_ready && beat == 5;
	// cfg_ready is the adapter's issue credit. A held configuration
	// word has no separate DONE reply and must drain before retirement.
	wire drained = quiet && cfg_ready;

	always_comb begin
		address = {3'b0,index};
		case (state)
			REQ,TAKE: address = 13'd1024 + {1'b0,desc_base} + {4'd0,n};
			HEAD,SKIP_READ: address = {3'b0,index} + 13'd1;
			ARG1: address = {3'b0,index} + 13'd2;
			default: ;
		endcase
	end
	assign cfg_valid = !CHECK && state == CONFIGURE && pp_free && !broken;
	assign group_valid = !CHECK && state == GROUP && group_ok;
	assign row_valid = !CHECK && row_ok && (state == ROW_REQ || (state == LUT_REQ && drained));
	assign row_managed = state == LUT_REQ || uniform_managed;
	assign blit_valid = !CHECK && state == SEND && blit_ok;
	assign blit_data = store_band ? band_word : x_word;
	// A nonempty clipped group always has coverage. Reserve zero
	// coverage for a write-only span, including both boundary lanes.
	wire [12:0] last_pixel = right - 13'd1;
	wire [7:0] final_word = last_pixel[9:2] - left[9:2];
	assign group_x = constant_program ? fill_color : cursor_x;
	assign group_y = constant_program ? {left[1:0],last_pixel[1:0],final_word} : cursor_y;
	wire [1:0] scale = result_format < 2 ? 0 : result_format-1'b1;
	assign group_word = {bank,row_word+({5'd0,cursor_x} << scale)};
	genvar k;
	generate
	for (k=0;k<4;k++) begin : coverage
		wire [12:0] x = {3'd0,cursor_x,k[1:0]};
		assign group_mask[k] = !constant_program && x >= left && x < right;
	end

	endgenerate
	cp_score scoreboard (
		.clk,.reset,.clear(launch),.group_take,.group_done,.group_error,
		.row_take,.row_done,.row_error,.blit_take,.blit_done,.blit_error,
		.band(bank),.managed(wait_vram),
		.row_managed(row_managed && !(stored_low && row_base[23])),
		.src(store_band ? (bank ? 3'd4 : 3'd3) : xs),.dst(store_band ? 3'd0 : xd),
		.source_used(store_band || x_read),.group_ok,.row_ok,.blit_ok,.quiet,.pp_free,.broken
	);
	generate
	if (CHECK || SINGLE) begin : prepass
		wire unused_busy;
		wire [24:0] unused_end;
		wire [24:0] last_byte = unused_end - 25'd1;
		wire report = state == SURF_WAIT && surf_done && surf_code == 0 &&
			d3[31] && d3[14:12] == 0 && (d3[6:4] == 0 || d3[9]);
		// Raw frame words are speculative until verdict. All ranges are inclusive.
		assign events = reset ? 34'd0 :
			job && !metadata && state == BAND_PREP ? {2'd1,8'd0,band_base} :
			job && !metadata && state == BAND_CHECK ? {2'd2,8'd0,band_stride} :
			job && !metadata && state == CHECK_INPUT && check_slot == 0 ?
				{2'd2,1'b1,5'd0,target_height,target_bytes} :
			done ? {2'd3,6'b0,(reason == 0 ? 10'd0 : index),12'd0,reason} :
			take && action == FRAME && (n < 2 || n == 5) ? {2'd1,q} :
			report ? {2'd2,16'd0,last_byte[23:16],d0[23:16]} : 34'd0;
		surface check_surface (
			.clk,.reset,.start(state == SURF_START),.reserved(tail),
			.base(d0),.size(d1),.stride(d2),.flags(d3),.pair_valid,.pages,
			.busy(unused_busy),.done(surf_done),.reason(surf_code),.extent(unused_end)
		);
	end else begin : no_check
		assign events = 0;
		assign surf_done = 1;
		assign surf_code = 0;
	end
	endgenerate
	cp_transfer transfer (
		.clk,.reset,.start(state == X_START),.op(op[2:0]),
		.load(take && action == TRANSFER_DESC),.load_s(take && action == SRC),
		.load_d(take && action == DST),.number(n[3:0]),.q,.pages,.front(fronts),
		.slot_s(src_slot),.slot_d(dst_slot),.done(x_done),.omit(x_omit),.error(x_error),
		.src(xs),.dst(xd),.source_used(x_read),.beat,.word_out(x_word)
	);
	always_ff @(posedge clk) begin
		if (cfg_valid && cfg_ready && cfg_addr < 28 && resume != ROW && resume != RESTORE)
			shadow[cfg_addr[4:0]] <= cfg_data;
		shadow_q <= shadow[row_first + {1'b0,ri}];
		row_product <= cursor_y * row_pitch;
		band_product <= band_top * band_stride;
		band_size <= pitch * band_height;
	end
	task automatic refuse(input logic [3:0] why);
		begin
			reason <= why;
			state <= FINISH;
		end
	endtask
	task automatic read_desc(input action_t kind,input logic [11:0] first,input logic [8:0] last);
		begin
			action <= kind;
			desc_base <= first;
			final_n <= last;
			n <= 0;
			tail <= 0;
			state <= REQ;
		end
	endtask
	task automatic config_word(input logic [8:0] a,input logic [31:0] v,input state_t after_cfg);
		begin
			cfg_data <= v;
			cfg_addr <= a;
			resume <= after_cfg;
			state <= CHECK ? after_cfg : CONFIGURE;
		end
	endtask
	`include "cp_descriptors.svh"
	`include "cp_dispatch.svh"
	`include "cp_draw.svh"

	task automatic load_entry;
	begin
		if (op == VTAB)
			config_word({1'b1,imm[9:8],lut_index[5:0]},row_data,
				lut_index == lut_last ? ADVANCE : LUT_REQ);
		else
			config_word(128,{lut_index,row_data[23:0]},lut_index == lut_last ? ADVANCE : LUT_REQ);
		lut_index <= lut_index + 1'b1;
		d0 <= d0 + 4;
	end
	endtask

	always_ff @(posedge clk) begin
		done <= 0;
		if (reset) begin
			state <= IDLE;
			failed <= 0;
		end else if (!CHECK && broken && state != ABORTED)
			state <= FAULT;
		else case (state)
			IDLE: if (launch) begin
				fronts <= front;
				index <= 0;
				budget <= 4096;
				loops <= 0;
				calls <= 0;
				band_open <= 0;
				reason <= 0;
				program_set <= 0;
				numerical <= 0;
				result_format <= 0;
				tex4 <= 0;
				tex8 <= 0;
				inputs <= 0;
				maps <= 0;
				tables <= 0;
				managed <= 0;
				constant_program <= 0;
				row_count <= 0;
				u <= 0;
				read_desc(FRAME,0,(CHECK || metadata) ? 15 : 5);
			end
			INIT: begin
				config_word({4'd0,u},initial_u(u),u == 27 ? FETCH : INIT);
				u <= u + 1'b1;
			end
			REQ: state <= TAKE;
			TAKE: descriptor_word();
			NEXT_D: next_descriptor();
			FRAME_CHECK,FRAME_PAIR: check_frame();
			SURF_START: state <= SURF_WAIT;
			SURF_WAIT: if (surf_done) begin
				if (surf_code != 0)
					refuse(surf_code);
				else if (desc_base == 496)
					state <= SINGLE ? FINISH : FETCH;
				else
					read_desc(SURFACE,desc_base+12'd16,15);
			end
			FETCH: state <= HEAD;
			HEAD: header();
			ARG1: begin
				arg0 <= q;
				state <= argc(op) == 2 ? ARG2 : EXECUTE;
			end
			ARG2: begin
				arg1 <= q;
				state <= EXECUTE;
			end
			EXECUTE: execute_op();
			SKIP_READ: state <= SKIP_TEST;
			SKIP_TEST: skip_next();
			ADVANCE: if (next_pc[10])
				refuse(TARGET);
			else begin
				index <= next_pc[9:0];
				state <= FETCH;
			end
			CONFIGURE: if (cfg_ready && cfg_valid) state <= resume;
			LUT_REQ: if (row_take) state <= LUT_WAIT;
			LUT_WAIT: if (row_done) load_entry();
			BARRIER: if (drained) state <= ADVANCE;
			FINISH: if (CHECK || drained) begin
				done <= 1;
				state <= IDLE;
			end
			FAULT: ;
			ABORTED: ;
			X_START: state <= X_WAIT;
			X_WAIT: if (x_done) begin
				if (x_error != 0)
					refuse(x_error);
				else begin
					beat <= 0;
					state <= CHECK || x_omit ? ADVANCE : SEND;
				end
			end
			default: render_step();
		endcase
		if (!reset && state == FAULT && quiet) begin
			// Retire the error once. A failed engine stays parked until reset.
			state <= ABORTED;
			reason <= ENGINE;
			done <= 1;
			failed <= 1;
		end
	end
endmodule
