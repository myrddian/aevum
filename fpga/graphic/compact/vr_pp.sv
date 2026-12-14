// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module vr_pp (
	`include "pp_ports.svh"
);
	typedef enum logic [4:0] {
		FREE, BIND, RESULT, DST_REQ, DST_WAIT, LAUNCH, EXEC, PUT_REQ, PUT_WAIT,
		ROW_REQ, ROW_WAIT, SAMPLE, LOCAL_REQ, LOCAL_WAIT, REPLY, MAN_NEXT, MAN_REQ, MAN_WAIT
	} state_t;
	state_t state;
	wire [41:0] in = issue_fwd.payload;
	wire [8:0] ca = in[40:32];
	wire [31:0] cd = in[31:0];
	wire [2:0] cs = ca[4:2];
	wire idle;
	wire ready = state == FREE && idle && !reset;
	wire take = ready && issue_fwd.valid && issue_fwd.op != 3;
	wire cfg = take && issue_fwd.op == 0;
	wire bind_write = cfg && ca >= 64 && ca < 96;
	wire direct = ca < 28 || (ca >= 32 && ca < 64);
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
	logic [7:0] managed;

	logic [41:0] command;
	logic [31:0] dst, result;
	logic failed;
	wire [13:0] band = command[17:4];
	wire [23:0] row_addr = command[23:0];
	wire rv,ov,ofault;
	wire [1:0] kind;
	wire [2:0] req_slot;
	wire [3:0] mask,ow;
	wire [95:0] offsets;
	wire [31:0] out_data;
	logic [31:0] out_word;
	logic [3:0] write_mask, present;
	logic [63:0] response;
	cons32_pp engine (
		.clk,.reset,.cfg_we,.cfg_addr,.cfg_data,.start(state == LAUNCH),
		.group_x(command[41:34]),.row_y(command[33:22]),.active(command[21:18]),
		.dst,.last_pc(command[3:0]),.idle,
		.req_valid(rv),.req_kind(kind),.req_slot,.req_mask(mask),.req_offset(offsets),
		.req_ready(state == EXEC),.rsp_valid(state == REPLY),.rsp_fault(failed),
		.rsp_present(present),.rsp_data(response),
		.out_valid(ov),.out_fault(ofault),.out_mask(ow),.out_data,.out_ready(state == EXEC)
	);
	assign shade_fwd = {ready,state == RESULT,state == RESULT && failed,result};

	// The CP admits only surfaces contained in their address space. A lookup
	// can still fall outside its binding (e.g. a tile index from a map).
	logic [23:0] origin;
	logic [24:0] length;
	logic external_read;
	wire [3:0] active;
	wire [95:0] absolute;
	wire [63:0] remapped;
	logic high_part;
	wire [63:0] payload;
	logic [63:0] low_words;
	wire [63:0] merged;
	genvar k;
	generate for (k=0;k<4;k++) begin : access
		wire [23:0] off = offsets[k*24+:24];
		wire [23:0] first = origin + off;
		wire [24:0] count = kind == 1 ? 25'd2 : 25'd1;
		assign active[k] = mask[k] && {1'b0,off}+count <= length;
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
		assign payload[k*16+:16] = kind == 1 ?
			{first[15:1],1'b0} + (high_part ? 16'd2 : 16'd0) : first[15:0];
		assign merged[k*16+:16] = high_part ?
			{local_rev.data[k*16+:8],low_words[k*16+8+:8]} : local_rev.data[k*16+:16];
		// Independent byte lookups, one per SIMD lane.
		(* ramstyle="M10K, no_rw_check" *) logic [31:0] remap [0:255];
		logic [31:0] word_q;
		always_ff @(posedge clk) begin
			if (cfg && ca[8]) remap[ca[7:0]] <= cd;
			word_q <= remap[{req_slot[1:0],off[7:2]}];
		end
		assign remapped[k*16+:16] = {8'b0,word_q[off[1:0]*8+:8]};
	end endgenerate

	wire store = state == PUT_REQ;
	wire band_req = store || state == DST_REQ;
	wire row_req = state == ROW_REQ;
	wire send = band_req || row_req || state == LOCAL_REQ;
	assign local_fwd.valid = send && !reset;
	assign local_fwd.op = band_req ? 2'd3 : row_req ? 2'd2 : {1'b0,kind[0]};
	assign local_fwd.mask = band_req ? (store ? write_mask : 4'b0) : row_req ? 4'hf : present;
	assign local_fwd.payload = band_req ? {out_word,18'd0,band} :
		row_req ? {48'd0,row_addr[15:0]} : payload;

	logic is_row;
	logic [1:0] lane;
	logic upper;
	wire [23:0] lane_addr = absolute[lane*24+:24];
	wire half = !is_row && kind == 1 && !lane_addr[0];
	wire [23:0] requested = is_row ? row_addr + {22'd0,lane} : lane_addr + {23'd0,upper};
	assign demand_fwd = {state == MAN_REQ && !reset,requested,half};
	task automatic advance_lane;
		begin
			upper <= 0;
			lane <= lane+1'b1;
			state <= &lane ? (is_row ? RESULT : REPLY) : MAN_NEXT;
		end
	endtask

	// Decode one accepted command. All mutations still occur on the accepting edge.
	task automatic accept_issue;
		begin
			failed <= 0;
			command <= in;
			result <= 0;
			case (issue_fwd.op)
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
				1: state <= DST_REQ;
				2: begin
					is_row <= 1;
					lane <= 0;
					upper <= 0;
					if (in[23:0] > (in[24] ? 24'hfffffc : 24'h00fffc)) begin
						state <= RESULT;
						failed <= 1;
					end else state <= in[24] ? MAN_NEXT : ROW_REQ;
				end
				default: state <= FREE;
			endcase
		end
	endtask

	always_ff @(posedge clk) begin
		if (reset) begin
			state <= FREE;
			failed <= 0;
		end else case (state)
			FREE: if (take) accept_issue();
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
			EXEC: if (ov) begin
				failed <= ofault;
				write_mask <= ow;
				out_word <= out_data;
				state <= ofault || ow == 0 ? RESULT : PUT_REQ;
			end else if (rv) begin
				origin <= bases[req_slot];
				length <= extents[req_slot];
				external_read <= managed[req_slot];
				is_row <= 0;
				lane <= 0;
				upper <= 0;
				high_part <= 0;
				response <= 0;
				state <= SAMPLE;
			end
			SAMPLE: begin
				present <= kind == 2 ? mask : active;
				if (kind == 2) begin
					response <= remapped;
					state <= REPLY;
				end else state <= external_read ? MAN_NEXT : LOCAL_REQ;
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
			MAN_NEXT: if (is_row || present[lane]) state <= MAN_REQ;
					  else advance_lane();
			MAN_REQ: if (demand_rev.ready) state <= MAN_WAIT;
			MAN_WAIT: if (demand_rev.done) begin
				if (demand_rev.fault) begin
					failed <= 1;
					state <= is_row ? RESULT : REPLY;
				end else if (is_row) begin
					result[lane*8+:8] <= demand_rev.data[7:0];
					advance_lane();
				end else if (kind == 1 && !half && !upper) begin
					response[lane*16+:8] <= demand_rev.data[7:0];
					upper <= 1;
					state <= MAN_REQ;
				end else begin
					if (upper) response[lane*16+8+:8] <= demand_rev.data[7:0];
					else response[lane*16+:16] <= demand_rev.data;
					advance_lane();
				end
			end
			REPLY: state <= EXEC;
			PUT_REQ: if (local_rev.ready) state <= PUT_WAIT;
			PUT_WAIT: if (local_rev.done) begin
				failed <= local_rev.fault;
				state <= RESULT;
			end
			ROW_REQ: if (local_rev.ready) state <= ROW_WAIT;
			ROW_WAIT: if (local_rev.done) begin
				result <= local_rev.data[31:0];
				failed <= local_rev.fault;
				state <= RESULT;
			end
			RESULT: state <= FREE;
			default: state <= FREE;
		endcase
	end
endmodule
