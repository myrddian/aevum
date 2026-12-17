// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Managed reads and persistent scratch share one 64 KiB bank array.
// All bus transfers sample clk rising. Reset cancels work and clears ownership.
module vr_refill (
	`include "refill_ports.svh"
);
	typedef enum logic [3:0] {
		IDLE, CLEAR, SELECT, CHECK, OFFER, FILL, ACCESS, WAIT_DATA, REPLY, FAILED
	} state_t;
	state_t state;
	logic [95:0] addresses;
	logic [3:0] pending, group_mask, beat;
	logic [16:0] sector;
	logic [31:0] result;
	logic way, bypass;
	wire [1:0] first = pending[0] ? 2'd0 : pending[1] ? 2'd1 : pending[2] ? 2'd2 : 2'd3;
	wire [16:0] next_sector = addresses[first*24+7+:17];
	// Keep the full tag so the permutation is reversible. Scratch still
	// owns physical lines. Snoop, fill and both hit paths use the same set.
	function automatic [5:0] cache_index(input logic [16:0] key);
		`ifdef PP_FOLDED
		cache_index = key[7:2] ^ key[13:8];
		`else
		cache_index = key[7:2];
		`endif
	endfunction
	wire [5:0] set_index = cache_index(sector);
	wire [8:0] tag = sector[16:8];
	wire [3:0] part = 4'b1 << sector[1:0];
	wire [3:0] left = pending & ~group_mask;
	wire [3:0] matches_sector;
	wire [63:0] physical;
	wire ram_ready, ram_done;
	wire [31:0] ram_data;
	// A one-entry input register decouples the bus from sector selection.
	// A single-sector hit advances to the banks while the next lookup starts.
	logic split, queued, fast_valid, fast_live, fast_done;
	logic [95:0] incoming;
	logic [3:0] incoming_mask, fast_mask;
	logic [63:0] fast_addr;
	logic [31:0] fast_data;
	wire [1:0] lane0 = incoming_mask[0] ? 0 : incoming_mask[1] ? 1 : incoming_mask[2] ? 2 : 3;
	wire [16:0] incoming_sector = incoming[lane0*24+7+:17];
	wire fast_hit, start_lookup;
	wire idle = state == IDLE && ram_ready && !reset;
	wire draining = fast_valid || fast_live || fast_done;
	assign rd_ready = idle && !queued && !draining && !demand_fwd.valid;
	assign rd_done = state == IDLE && ram_done && !fast_live && !reset;
	assign demand_rev.ready = !reset && initialized && !rd_valid && !(ram_done && !fast_live) &&
		(!queued || start_lookup) && (state != CLEAR);
	wire accept = demand_rev.ready && demand_fwd.valid;
	assign demand_rev.done = !reset && (fast_done || state == REPLY || state == FAILED);
	assign demand_rev.fault = !reset && state == FAILED;
	assign demand_rev.data = fast_done ? fast_data : result;
	assign fill_fwd = {state == OFFER && !reset,sector};
	wire bad_fill = fill_rev.fault || fill_rev.last != (fill_rev.give && &beat);
	wire receive = state == FILL && fill_rev.give && !bad_fill;
	wire publish = receive && &beat && !bypass;

	// The first explicit write owns its physical line until reset. Start
	// with the written row and clear the remaining 63 rows in circular order.
	logic [127:0] owned;
	wire [63:0] lower_owned = owned[63:0], upper_owned = owned[127:64];
	logic [12:0] clear_row;
	wire [6:0] slot = wr_row[12:6];
	wire claim = |wr_mask && !owned[slot];
	wire [63:0] initial_data;
	always_ff @(posedge clk) begin
		if (reset) owned <= 0;
		else if (claim) begin
			owned[slot] <= 1;
			clear_row <= {slot,wr_row[5:0]+6'd1};
		end else if (state == CLEAR)
			clear_row[5:0] <= clear_row[5:0]+6'd1;
	end
	logic [5:0] last_clear;
	always_ff @(posedge clk)
		if (claim) last_clear <= wr_row[5:0]-6'd1;
	genvar i,w,k;
	generate for (i=0;i<8;i++) begin : initial_byte
		assign initial_data[i*8+:8] = wr_mask[i] ? wr_data[i*8+:8] : 8'd0;
	end endgenerate

	// Read both tags together. A completed VRAM write borrows the metadata
	// read port for one cycle. The fabric serializes writes with fill bursts.
	logic [5:0] init_set;
	logic [16:0] snoop;
	logic invalidating;
	wire invalidate = cache_fwd.invalidate;
	wire [5:0] lookup = invalidate ? cache_index(cache_fwd.sector) :
		state == SELECT ? cache_index(next_sector) : start_lookup ? cache_index(incoming_sector) : set_index;
	logic [63:0] victim;
	logic [1:0] locked;
	wire [1:0] same, vacant, hit;
	wire choose = locked[0] || (!locked[1] && !same[0] &&
		(same[1] || (!vacant[0] && (vacant[1] || victim[set_index]))));
	wire examine = state == CHECK && !invalidate && !invalidating && ram_ready;
	wire whole = matches_sector == pending;
	assign fast_hit = examine && !split && whole && (|hit || !pending);
	assign start_lookup = queued && (idle || fast_hit) && !invalidate && !invalidating;
	always_ff @(posedge clk) begin
		if (reset) begin
			queued <= 0;
			fast_valid <= 0;
			fast_live <= 0;
			fast_done <= 0;
		end else begin
			if (accept || start_lookup) queued <= accept;
			if (accept) begin
				incoming <= demand_fwd.address;
				incoming_mask <= demand_fwd.mask;
			end
			if (ram_ready) begin
				fast_valid <= fast_hit;
				fast_live <= fast_valid;
			end
			if (fast_hit) fast_mask <= pending;
			fast_done <= fast_live && ram_done;
			if (fast_live && ram_done) fast_data <= ram_data;
		end
	end
	always_ff @(posedge clk) begin
		if (reset) begin
			init_set <= 0;
			invalidating <= 0;
			victim <= 0;
		end else begin
			if (!initialized) init_set <= init_set+1'b1;
			invalidating <= invalidate;
			snoop <= cache_fwd.sector;
			locked <= {upper_owned[lookup],lower_owned[lookup]};
			if (examine && |pending && !(&locked)) victim[set_index] <= !choose;
		end
	end
	generate for (w=0;w<2;w++) begin : directory
		(* ramstyle = "MLAB, no_rw_check" *) logic [12:0] entries [0:63];
		logic [12:0] q;
		wire [3:0] valid = q[3:0];
		wire [8:0] key = q[12:4];
		assign vacant[w] = valid == 0;
		assign same[w] = !locked[w] && key == tag && |valid;
		assign hit[w] = same[w] && |(valid & part);
		wire replace_line = examine && |pending && !locked[w] && choose == w[0] && !same[w];
		wire [3:0] kept = valid & ~(4'b1 << snoop[1:0]);
		// A single physical write address lets Quartus infer the tag RAM.
		wire update = !initialized || (invalidating && key == snoop[16:8]) ||
			replace_line || (publish && way == w[0]);
		wire [5:0] index = !initialized ? init_set : invalidating ? cache_index(snoop) : set_index;
		wire [12:0] entry = !initialized ? 13'd0 : invalidating ? {key,kept} :
			replace_line ? {tag,4'd0} : {tag,valid | part};
		always_ff @(posedge clk) begin
			q <= entries[lookup];
			if (update) entries[index] <= entry;
		end
	end endgenerate

	// A normal miss populates TRAM directly. With both ways reserved the
	// requested bytes are captured from the stream without writing TRAM.
	wire fill_write = receive && !bypass;
	wire [12:0] bank_row = state == CLEAR ? clear_row :
		state == FILL ? {way,set_index,sector[1:0],beat} : wr_row;
	wire [7:0] bank_mask = state == CLEAR || fill_write || claim ? 8'hff : wr_mask;
	wire [63:0] bank_data = state == CLEAR ? 64'd0 : state == FILL ?
		read_data_fwd.data : claim ? initial_data : wr_data;
	cons32_input_tram banks (
		.clk,.reset,.initialized,
		.rd_valid(rd_valid || fast_valid || state == ACCESS),
		.rd_mask(fast_valid ? fast_mask : state == ACCESS ? group_mask : rd_mask),
		.rd_addr(fast_valid ? fast_addr : state == ACCESS ? physical : rd_addr),
		.rd_ready(ram_ready),.rd_done(ram_done),.rd_data(ram_data),
		.wr_row(bank_row),.wr_mask(bank_mask),.wr_data(bank_data)
	);
	generate for (k=0;k<4;k++) begin : lane
		wire [23:0] address = addresses[k*24+:24];
		assign matches_sector[k] = pending[k] && address[23:7] == sector;
		assign physical[k*16+:16] = {way,set_index,address[8:0]};
		always_ff @(posedge clk)
			if (fast_hit) fast_addr[k*16+:16] <= {hit[1],set_index,address[8:0]};
		logic visible;
		always_ff @(posedge clk) begin
			if (rd_valid) visible <= owned[rd_addr[k*16+9+:7]];
			if (state == IDLE || start_lookup) result[k*8+:8] <= 0;
			else if (state == WAIT_DATA && ram_done && group_mask[k])
				result[k*8+:8] <= ram_data[k*8+:8];
			else if (receive && bypass && group_mask[k] && address[6:3] == beat)
				result[k*8+:8] <= read_data_fwd.data[address[2:0]*8+:8];
		end
		assign rd_data[k*8+:8] = visible ? ram_data[k*8+:8] : 8'd0;
	end endgenerate

	always_ff @(posedge clk) begin
		if (reset) state <= IDLE;
		else if (start_lookup) begin
			split <= 0;
			addresses <= incoming;
			pending <= incoming_mask;
			sector <= incoming_sector;
			state <= CHECK;
		end else case (state)
			IDLE: if (claim) state <= CLEAR;
			CLEAR: if (clear_row[5:0] == last_clear) state <= IDLE;
			SELECT: if (!invalidate && !invalidating) begin
				sector <= next_sector;
				state <= CHECK;
			end
			CHECK: if (!examine) state <= SELECT;
			else if (fast_hit) state <= IDLE;
			else begin
				way <= choose;
				bypass <= &locked;
				group_mask <= matches_sector;
				split <= 1;
				state <= |hit ? ACCESS : OFFER;
			end
			OFFER: if (fill_rev.take) begin
				beat <= 0;
				state <= FILL;
			end
			FILL: if (bad_fill) state <= FAILED;
			else if (fill_rev.give) begin
				beat <= beat+1'b1;
				if (&beat && bypass) begin
					pending <= left;
					state <= |left ? SELECT : REPLY;
				end else if (&beat) state <= ACCESS;
			end
			ACCESS: if (ram_ready) state <= WAIT_DATA;
			WAIT_DATA: if (ram_done) begin
				pending <= left;
				state <= |left ? SELECT : REPLY;
			end
			default: state <= IDLE;
		endcase
	end
endmodule
