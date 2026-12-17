// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// 64 sets x two ways x four words. Each word bank has one read and
// one write port. A 48-bit instruction can cross a line or a set wrap.
module cons32_icache #(parameter integer RAM_BITS=24) (
	input wire clk, reset, flush, arriving, bus_error, admitted, wide,
	input wire [31:0] front, tail, next_npc, bus_addr,
	input wire [127:0] refill_data,
	input wire [3:0] refill_mask,
	input wire snoop, external_write,
	input wire [31:0] snoop_addr, external_addr, external_length,
	output wire [31:0] first, second,
	output wire [7:0] dispatch_opcode,
	output wire first_error, second_error,
	output wire [1:0] queued
);
	// Reference and clock contract in ../split/cache-ram.md.
	// Parallel RAM lookups. Physical tags use the late MMU result.
	// The set and lane are entirely within a 4 KiB page.
	function automatic [15:0] key(input [31:0] address);
		return {address[31],{(25-RAM_BITS){1'b0}},address[RAM_BITS-1:10]};
	endfunction
	wire [5:0] set_id=bus_addr[9:4];
	wire [31:0] successor={next_npc[31:2],2'b00}+4;
	wire dma=external_write && external_length!=0;
	wire aligned=dma && external_length==16 && external_addr[3:0]==0;
	wire written=snoop && (snoop_addr >> RAM_BITS)==0;
	wire [31:0] drop=dma ? external_addr : snoop_addr;
	wire [31:0] other=drop+4;
	wire straddle=written && drop[3:0]>12;
	wire collision=written && (drop[31:4]==bus_addr[31:4] ||
		(straddle && other[31:4]==bus_addr[31:4]));
	wire install=arriving && !flush && !bus_error && !dma && !collision && !reset;
	// Register the store with its RAM lookup. A hit is suppressed in
	// the comparison cycle, before the scoreboard commits the removal.
	logic check0, check1;
	logic [31:0] address0, address1;
	always_ff @(posedge clk) begin
		check0<=!reset && (written || aligned);
		check1<=!reset && straddle;
		address0<=drop;
		address1<=other;
	end

	logic [63:0] lru;
	wire [1:0] present, same, hit0, hit1, pick_head, pick_tail;
	wire select_way=same[0] ? 0 : same[1] ? 1 : !present[0] ? 0 : !present[1] ? 1 : lru[set_id];
	wire [31:0] word0[2], word1[2];
	// Select short/wide opcode before the physical tag returns.
	(* keep = "true" *) wire [7:0] decoded[2];
	genvar way, port, lane;
	generate for (way=0;way<2;way++) begin : ways
		wire write=install && select_way==way;
		wire [19:0] old_record;
		wire [3:0] mask=refill_mask | (same[way] ? old_record[3:0] : 4'b0);
		wire [19:0] record={key(bus_addr),mask};
		cons32_cache_bank #(.WIDTH(20),.BITS(6)) refill (
			.clk,.write,.dest(set_id),.data(record),.lookup(set_id),.q(old_record));

		// All read ports see the same committed tag and lane mask.
		wire [5:0] row[4];
		assign row[0]=next_npc[9:4];
		assign row[1]=successor[9:4];
		assign row[2]=drop[9:4];
		assign row[3]=other[9:4];
		wire [19:0] result[4];
		logic [19:0] forwarded;
		always_ff @(posedge clk) if (write) forwarded<=record;
		for (port=0;port<4;port++) begin : directory
			(* ramstyle="M10K, no_rw_check" *) logic [19:0] entries[0:63];
			logic [19:0] sampled;
			logic bypass;
			always_ff @(posedge clk) begin
				sampled<=entries[row[port]];
				if (write) entries[set_id]<=record;
				bypass<=write && row[port]==set_id;
			end
			assign result[port]=bypass ? forwarded : sampled;
		end

		logic [63:0] live;
		wire kill0=check0 && result[2][19:4]==key(address0);
		wire kill1=check1 && result[3][19:4]==key(address1);
		wire [63:0] usable=live & ~(kill0 ? 64'b1<<address0[9:4] : 64'b0)
			& ~(kill1 ? 64'b1<<address1[9:4] : 64'b0);
		always_ff @(posedge clk) begin
			if (reset || (dma && !aligned)) live<=0;
			else live<=usable | (write ? 64'b1<<set_id : 64'b0);
		end
		assign present[way]=usable[set_id];
		assign same[way]=present[way] && old_record[19:4]==key(bus_addr);
		// The data mux may select a stale word while a snoop is pending.
		// Only the independently qualified hit may make it visible.
		assign pick_head[way]=live[front[9:4]] && result[0][19:4]==key(front);
		assign pick_tail[way]=live[tail[9:4]] && result[1][19:4]==key(tail);
		assign hit0[way]=usable[front[9:4]] && pick_head[way] && result[0][{3'b0,front[3:2]}];
		assign hit1[way]=usable[tail[9:4]] && pick_tail[way] && result[1][{3'b0,tail[3:2]}];

		// One simultaneous read per lane suffices. Only lane zero may
		// be in the next line when the head is in lane three.
		wire [31:0] words[4];
		for (lane=0;lane<4;lane++) begin : payload
			(* ramstyle="M10K, no_rw_check" *) logic [31:0] ram[0:63];
			wire [5:0] index=lane==0 ? successor[9:4] : next_npc[9:4];
			wire enable=write && refill_mask[lane];
			logic [31:0] sampled, incoming;
			logic bypass;
			always_ff @(posedge clk) begin
				sampled<=ram[index];
				bypass<=enable && set_id==index;
				if (enable) begin
					ram[set_id]<=refill_data[32*lane+:32];
					incoming<=refill_data[32*lane+:32];
				end
			end
			assign words[lane]=bypass ? incoming : sampled;
		end
		assign word0[way]=words[front[3:2]];
		assign word1[way]=words[tail[3:2]];
		wire [15:0] slot=front[1] ? word0[way][31:16] : word0[way][15:0];
		assign decoded[way]=slot[7:0]==8'hfe ? slot[15:8] : slot[7:0];
	end endgenerate

	always_ff @(posedge clk) begin
		if (reset) lru<=0;
		else begin
			if (admitted) lru[front[9:4]]<=hit0[0];
			if (admitted && wide) lru[tail[9:4]]<=hit1[0];
			if (install) lru[set_id]<=!select_way;
		end
	end
	assign dispatch_opcode=pick_head[1] ? decoded[1] : decoded[0];
	assign first=pick_head[1] ? word0[1] : word0[0];
	assign second=pick_tail[1] ? word1[1] : word1[0];
	// A bus error only belongs to the outstanding physical word.
	logic rejected;
	logic [29:0] failed_word;
	always_ff @(posedge clk) begin
		if (reset || flush || external_write || snoop) rejected<=0;
		else if (arriving && bus_error) begin
			rejected<=1;
			failed_word<=bus_addr[31:2];
		end
	end
	assign first_error=rejected && failed_word==front[31:2];
	assign second_error=rejected && failed_word==tail[31:2];
	assign queued=!(|hit0 || first_error) ? 0 : (|hit1 || second_error) ? 2 : 1;
endmodule
