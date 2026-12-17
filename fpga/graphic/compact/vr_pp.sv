// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module vr_pp (
	`include "pp_ports.svh"
);
	typedef enum logic [4:0] {
		FREE, BIND, RESULT, DST_REQ, DST_WAIT, LAUNCH, EXEC, PUT_REQ, PUT_WAIT,
		ROW_REQ, ROW_WAIT, SAMPLE, LOCAL_REQ, LOCAL_WAIT, REPLY, MAN_REQ, MAN_WAIT, ABORTED, CLEAR_REQ, VECTOR, TEXTURED
	} state_t;
	state_t state;
	v2_review_pkg::issue_fwd_t packet;
	wire [7:0] schedule;
	wire [41:0] in = packet.payload;
	wire [8:0] ca = in[40:32];
	wire [31:0] cd = in[31:0];
	wire [2:0] cs = ca[4:2];
	wire idle;
	// One command owns writeback. A second may enter the address
	// stage while the first group is waiting for a sample or a write.
	logic [15:0] dst_ops;
	logic streaming, queued;
	logic [13:0] next_band;
	// Only the port input decoder sees the offered word. Execution uses
	// the matching registered schedule, including on a spare promotion.
	wire [3:0] end_pc = issue_fwd.payload[3:0];
	wire [15:0] used = 16'hffff >> ~end_pc;
	wire offer_span = issue_fwd.payload[21:18] == 0 && end_pc == 1;
	wire span = schedule[7];
	wire needs_dst = schedule[6];
	wire arithmetic = schedule[5];
	wire textured = schedule[4];
	wire [3:0] vector_pc = schedule[3:0];
	logic extended_program, extended_dst;
	logic [1:0] format, result_part;
	wire [1:0] last_part = format == 3 ? 3 : format == 2 ? 1 : 0;
	wire offer_dst = extended_program ? extended_dst : |(dst_ops & used);
	always_ff @(posedge clk) begin
		if (reset) begin
			extended_program <= 0;
			extended_dst <= 0;
			format <= 0;
		end else if (take && packet.op == 0) begin
			if (ca == 28) begin
				extended_program <= |cd[7:4];
				extended_dst <= 0;
			end else if (ca == 29)
				format <= cd[1:0];
			else if (ca >= 32 && ca < 64) begin
				if (ca[0] ? cd[31:26] >= 24 : (|cd[10:5] || (cd[31:28] == 1 && |cd[19:17])))
					extended_program <= 1;
				if (!ca[0] && cd[31:28] == 4) extended_dst <= 1;
			end
		end
	end
	wire cfg, rv, ov, ofault, bind_write;
	logic [7:0] managed;
	wire ordered, tex_fault;
	`include "pp_writeback.svh"
	`include "pp_texture.svh"
	wire credit, take;
	wire terminal = error_q || (state == RESULT && failed);
	pp_issue_port rx (
		.clk,.reset,.stop(terminal),.config_window(state == FREE),.consume(take),
		.issue(issue_fwd),.decode({offer_span,offer_dst,offer_alu,offer_tex,offer_pc}),
		.credit,.head(packet),.decoded(schedule)
	);
	wire overlap = streaming && !queued && state != RESULT &&
		packet.op == 1 && !needs_dst && !span && !arithmetic && !textured;
	wire ready = (state == FREE || overlap || (state == VECTOR && arithmetic) ||
		(state == TEXTURED && textured && !tex_limit && !stopped)) && idle && !reset;
	assign take = ready && packet.valid && !terminal;
	assign cfg = take && packet.op == 0;
	assign bind_write = cfg && ca >= 64 && ca < 96;
	wire direct = ca < 30 || (ca >= 32 && ca < 64);
	wire cfg_we = (cfg && direct) || (bind_write && ca[0]);
	logic [31:0] size_word, stride_word;
	logic [23:0] base_word;
	logic [2:0] slot;
	logic [12:0] tail;
	logic [35:0] row_total;
	wire [11:0] rows_minus_one = size_word[27:16] - 12'd1;
	wire [12:0] width_px = size_word[12:0];
	wire [23:0] pitch = size_word[31:16] == 1 ? 24'd0 : stride_word[23:0];
	wire [31:0] shape = {4'b0,cd[27:16]-12'd1,4'b0,cd[11:0]-12'd1};
	wire [31:0] layout_word = {6'b0,cd[8],cd[2:0]==3,pitch};
	wire [6:0] cfg_addr = direct ? ca[6:0] : {3'b100,cs,ca[1]};
	wire [31:0] cfg_data = direct ? cd : ca[1] ? layout_word : shape;
	logic [23:0] bases [0:7];
	logic [24:0] extents [0:7];

	logic [41:0] command;
	logic [31:0] dst, result;
	logic failed;
	wire [13:0] band = command[17:4];
	wire [23:0] row_addr = command[23:0];
	wire [1:0] kind;
	wire [2:0] req_slot;
	wire [3:0] mask,ow;
	wire [95:0] offsets;
	wire [31:0] out_data;
	logic [31:0] out_word;
	logic [3:0] write_mask, present;
	logic [63:0] response;
	wire push = take && packet.op == 1;
	wire stream_start = push && !needs_dst && !span;
	assign vector_push = push && (vector_mode || texture_mode);
	assign vector_result = ordered && ov && !ofault && vector_space;
	assign packed_result = {write_part == last_part,ow,out_data,tags[head]+{12'd0,write_part}};
	wire [33:0] table_index;
	wire [31:0] table_data;
	wire [41:0] launch_word = state == LAUNCH ? command : in;
	cons32_pp #(.STREAM(1)) engine (
		.clk,.reset,.cfg_we,.cfg_addr,.cfg_data,.vector_mode,.texture_mode,.start(state == LAUNCH || stream_start),
		.group_x(launch_word[41:34]),.row_y(launch_word[33:22]),.active(launch_word[21:18]),
		.dst(stream_start ? 32'd0 : dst),.last_pc(vector_mode ? vector_pc : launch_word[3:0]),.idle,
		.table_index,.table_data,.req_valid(rv),.req_kind(kind),.req_slot,.req_mask(mask),.req_offset(offsets),
		.req_ready(state == EXEC || accept_sample),.rsp_valid(state == REPLY || tex_return),
		.rsp_fault(texture_mode ? demand_rev.fault : failed),
		.rsp_present(present),.rsp_data(texture_mode ? {32'd0,demand_rev.data} : response),
		.out_valid(ov),.out_fault(ofault),.out_mask(ow),.out_data,
		.out_ready(state == EXEC || (ordered && vector_space && !ofault))
	);
	assign shade_fwd = {credit,completed || state == RESULT,terminal,result};

	// The CP admits only surfaces contained in their address space. A lookup
	// can still fall outside its binding (e.g. a tile index from a map).
	logic [23:0] origin;
	wire [23:0] binding_base = state == TEXTURED ? bases[req_slot] : origin;
	logic [24:0] length;
	wire [24:0] binding_size = state == TEXTURED ? extents[req_slot] : length;
	logic external_read;
	wire [3:0] active;
	wire [95:0] absolute;
	logic [95:0] requested;
	wire [63:0] remapped;
	logic high_part;
	wire [63:0] payload;
	logic [63:0] low_words;
	wire [63:0] merged;
	genvar k;
	generate for (k=0;k<4;k++) begin : access
		wire [23:0] off = offsets[k*24+:24];
		wire [23:0] first = binding_base + off;
		wire [24:0] count = kind == 1 ? 25'd2 : 25'd1;
		assign active[k] = mask[k] && {1'b0,off}+count <= binding_size;
		assign absolute[k*24+:24] = first;
`ifdef VERILATOR
		// Keep the previous physical guard as an integration assertion.
		// REMAP has its own table and never accesses a bound surface.
		wire [24:0] limit = external_read ? 25'd16777216 :
			kind == 1 ? 25'd16384 : 25'd65536;
		always_ff @(posedge clk)
			if (!reset && state == SAMPLE && kind != 2 && active[k])
				assert ({1'b0,origin} + {1'b0,off} <= limit - count);
`endif
		// SAMPLE registers the absolute address for both local and managed reads.
		wire [15:0] local_address = requested[k*24+:16];
		assign payload[k*16+:16] = kind == 1 ?
			{local_address[15:1],1'b0} + (high_part ? 16'd2 : 16'd0) : local_address;
		assign merged[k*16+:16] = high_part ?
			{local_rev.data[k*16+:8],low_words[k*16+8+:8]} : local_rev.data[k*16+:16];
		// Independent byte lookups, one per SIMD lane.
		(* ramstyle="M10K, no_rw_check" *) logic [31:0] remap [0:255];
		logic [31:0] word_q;
		logic [1:0] lookup_byte;
		wire [7:0] lookup = table_index[k*8+:8];
		assign table_data[k*8+:8] = word_q[lookup_byte*8+:8];
		always_ff @(posedge clk) begin
			if (cfg && ca[8]) remap[ca[7:0]] <= cd;
			word_q <= remap[texture_mode ? {table_index[33:32],lookup[7:2]} : {req_slot[1:0],off[7:2]}];
			lookup_byte <= lookup[1:0];
		end
		assign remapped[k*16+:16] = {8'b0,word_q[off[1:0]*8+:8]};
	end endgenerate

	wire store = state == PUT_REQ;
	wire clear_req = state == CLEAR_REQ;
	wire band_req = store || clear_req || state == DST_REQ || ordered;
	wire row_req = state == ROW_REQ;
	wire send = ordered ? vector_write : band_req || row_req || state == LOCAL_REQ;
	assign local_fwd.valid = send && !reset;
	assign local_fwd.op = band_req ? 2'd3 : row_req ? 2'd2 : {1'b0,kind[0]};
	assign local_fwd.mask = ordered ? enables :
		band_req ? (store ? write_mask : 4'b0) : row_req ? 4'hf : present;
	assign local_fwd.payload = ordered ? {output_q[45:14],18'd0,output_q[13:0]} :
		clear_req ? {29'd0,command[41:22],1'b1,band} :
		band_req ? {out_word,18'd0,band} :
		row_req ? {48'd0,row_addr[15:0]} : payload;

	logic is_row;
	assign demand_fwd = {!reset && (state == MAN_REQ || (state == TEXTURED && sample_valid)),present,requested};

	// Remember exactly which program slots read the original band word.
	// A shorter program can reuse the prefix of an older one.
	always_ff @(posedge clk) begin
		if (reset)
			dst_ops <= 0;
		else if (cfg && ca >= 32 && ca < 64 && !ca[0])
			dst_ops[ca[4:1]] <= cd[31:28] == 4;
	end

	// Results and their band addresses leave in issue order. A terminal
	// fault discards the younger address and stops all external requests.
	always_ff @(posedge clk) begin
		if (reset) begin
			streaming <= 0;
			queued <= 0;
		end else if (state == RESULT) begin
			streaming <= queued && !failed;
			queued <= 0;
		end else if (push && !vector_mode && !texture_mode) begin
			streaming <= !needs_dst && !span && !extended_program;
			if (state != FREE) begin
				next_band <= in[17:4];
				queued <= 1;
			end
		end
	end

	// Decode the head command. A streamed successor needs only its band address here.
	task automatic accept_issue;
		begin
			failed <= 0;
			command <= in;
			result_part <= 0;
			result <= 0;
			case (packet.op)
				0: if (bind_write) case (ca[1:0])
					0: base_word <= cd[23:0];
					1: size_word <= cd;
					2: stride_word <= cd;
					3: begin
						slot <= cs;
						bases[cs] <= base_word;
						managed[cs] <= cd[9];
						row_total <= rows_minus_one * pitch;
						tail <= cd[2:0]==0 ? (width_px+13'd7)>>3 :
							cd[2:0]==2 ? (width_px+13'd1)>>1 : width_px;
						state <= BIND;
					end
				endcase
				1: state <= span ? CLEAR_REQ : vector_mode ? VECTOR : texture_mode ? TEXTURED : needs_dst ? DST_REQ : EXEC;
				2: begin
					is_row <= 1;
					present <= 4'hf;
					high_part <= 0;
					for (int j=0;j<4;j++)
						requested[j*24+:24] <= in[23:0] + 24'(j);
					if (in[23:0] > (in[24] ? 24'hfffffc : 24'h00fffc)) begin
						state <= RESULT;
						failed <= 1;
					end else state <= in[24] ? MAN_REQ : ROW_REQ;
				end
				default: state <= FREE;
			endcase
		end
	endtask

	task automatic execute_group;
		begin
			if (ov) begin
				failed <= ofault;
				write_mask <= ow;
				out_word <= out_data;
				if (!ofault && ow == 0 && result_part != last_part)
					result_part <= result_part + 1'b1;
				else
					state <= ofault || ow == 0 ? RESULT : PUT_REQ;
			end else if (rv) begin
				origin <= bases[req_slot];
				length <= extents[req_slot];
				external_read <= managed[req_slot];
				is_row <= 0;
				high_part <= 0;
				response <= 0;
				state <= SAMPLE;
			end
		end
	endtask

	always_ff @(posedge clk) begin
		if (reset) begin
			state <= FREE;
			failed <= 0;
		end else case (state)
			FREE: if (take) accept_issue();
			VECTOR,TEXTURED: begin
				if (accept_sample && rv) begin
					requested <= absolute;
					present <= active;
				end
				if (vector_fault)
					state <= ABORTED;
				else if (vector_done && outstanding == 1 && !vector_push)
					state <= FREE;
			end
			BIND: begin
				extents[slot] <= |row_total[35:25] ? 25'd0 : row_total[24:0]+{12'd0,tail};
				state <= FREE;
			end
			DST_REQ: if (local_rev.ready) state <= DST_WAIT;
			DST_WAIT: if (local_rev.done) begin
				failed <= local_rev.fault;
				dst <= local_rev.data[31:0];
				state <= local_rev.fault ? RESULT : LAUNCH;
			end
			LAUNCH: state <= EXEC;
			EXEC: execute_group();
			SAMPLE: begin
				requested <= absolute;
				present <= kind == 2 ? mask : active;
				if (kind == 2) begin
					response <= remapped;
					state <= REPLY;
				end else state <= external_read ? MAN_REQ : LOCAL_REQ;
			end
			LOCAL_REQ: if (local_rev.ready) state <= LOCAL_WAIT;
			LOCAL_WAIT: if (local_rev.done) begin
				failed <= local_rev.fault;
				if (!local_rev.fault && kind == 1 && origin[0] && !high_part) begin
					high_part <= 1;
					low_words <= local_rev.data;
					state <= LOCAL_REQ;
				end else begin
					response <= merged;
					state <= REPLY;
				end
			end
			MAN_REQ: if (demand_rev.ready) state <= MAN_WAIT;
			MAN_WAIT: if (demand_rev.done) begin
				failed <= demand_rev.fault;
				if (is_row) begin
					result <= demand_rev.data;
					state <= RESULT;
				end else begin
					for (int j=0;j<4;j++) begin
						if (high_part) response[j*16+8+:8] <= demand_rev.data[j*8+:8];
						else response[j*16+:8] <= demand_rev.data[j*8+:8];
						requested[j*24+:24] <= requested[j*24+:24] + 24'd1;
					end
					high_part <= 1;
					state <= kind == 1 && !high_part && !demand_rev.fault ? MAN_REQ : REPLY;
				end
			end
			REPLY: state <= EXEC;
			PUT_REQ,CLEAR_REQ: if (local_rev.ready) state <= PUT_WAIT;
			PUT_WAIT: if (local_rev.done) begin
				failed <= local_rev.fault;
				if (!local_rev.fault && result_part != last_part) begin
					result_part <= result_part + 1'b1;
					command[16:4] <= command[16:4] + 1'b1;
					state <= EXEC;
				end else
					state <= RESULT;
			end
			ROW_REQ: if (local_rev.ready) state <= ROW_WAIT;
			ROW_WAIT: if (local_rev.done) begin
				result <= local_rev.data[31:0];
				failed <= local_rev.fault;
				state <= RESULT;
			end
			RESULT: begin
				if (queued) command[17:4] <= next_band;
				state <= failed ? ABORTED : queued ? EXEC : FREE;
			end
			ABORTED: ;
			default: state <= FREE;
		endcase
	end
endmodule
