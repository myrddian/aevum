// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Physical cache, write-back, DMA probes and coherent instruction payload.
module cons32_data_path #(parameter bit ENABLED=1, WRITEBACK=1, parameter integer RAM_BITS=24) (
	input wire clk, reset, available_now, fetching, walking, own_done, failed, refused,
	input wire rpop, rpush, evicting, bus_done, retire,
	input wire probe, external_write, probe_clean, snoop_line,
	input wire [2:0] mem,
	input wire [1:0] bus_command,
	input wire [3:0] bus_lanes, bus_mask,
	input wire [31:0] data_pa, bus_addr, effective, source_m, bus_rdata, bus_wdata, external_addr,
	input wire [95:0] bus_extra,
	output logic response_valid,
	output logic [31:0] response_data,
	output wire data_hit, store_hit, replace_dirty, cache_dirty, probe_dirty,
	output wire [31:0] cached_data, local_addr, victim_addr, fetch_data,
	output wire [RAM_BITS-12:0] probe_tag,
	output wire [3:0] probe_mask, refill_mask,
	output wire [127:0] probe_data, refill_data
);
	generate if (ENABLED) begin : local_data
		wire load=mem==1 || mem==3 || rpop;
		wire store_word=mem==2 || rpush;
		wire store_byte=mem==4;
		wire [31:0] address=mem>=3 ? {data_pa[31:2],2'b0} : data_pa;
		wire local_ram=(address >> RAM_BITS)==0 && address[1:0]==0;
		wire bus_ram=(bus_addr >> RAM_BITS)==0 && bus_addr[1:0]==0;
		wire hit, dirty;
		wire available=available_now && !response_valid &&
			(bus_command==0 || (!WRITEBACK && fetching));
		wire [31:0] byte_mask=32'hff << {data_pa[1:0],3'b0};
		wire [31:0] merged=(cached_data & ~byte_mask) | ({4{source_m[7:0]}} & byte_mask);
		wire [31:0] payload=rpush ? effective : store_byte ? merged : source_m;
		wire complete=own_done && bus_ram && !failed && !refused;
		wire partial=complete && bus_command==2 && !(&bus_lanes);
		// A read-only stream need not displace unrelated dirty data.
		// The CSC still caches the fetched word on these read misses.
		wire allocate=complete && (&bus_lanes) && (!WRITEBACK || (bus_command==1 && !dirty));
		wire clean=evicting && bus_done && !failed && !refused;
		// Fetch refills also observe modified code, even if the shared
		// cache or SDRAM still has the old instruction.
		wire [31:0] lookup=(probe || external_write) ? external_addr :
			(WRITEBACK && fetching) || walking || bus_done ? bus_addr : address;
		assign local_addr=address;
		assign data_hit=available && load && hit;
		// Commit a local store on acceptance, including a successful dirty
		// replacement. The held MIR consumes its acknowledgement next cycle.
		assign store_hit=WRITEBACK && ((available && local_ram &&
			((store_word && (hit || !dirty)) || (store_byte && hit))) || (clean && store_word));
		assign replace_dirty=WRITEBACK && local_ram && dirty && !hit && store_word;
		// The M10Ks are read on the falling edge. Only this rising-edge
		// response can supply an operand. A fault never produces a response.
		// Keep it across CPU holds, snoops and a multi-clock consumer.
		wire read_reply=own_done && !failed && bus_command==1;
		always_ff @(posedge clk) begin
			if (reset || retire) response_valid<=0;
			else if (data_hit || store_hit || read_reply) response_valid<=1;
			if (data_hit || read_reply) response_data<=read_reply ? bus_rdata : cached_data;
		end
		assign victim_addr={{(32-RAM_BITS){1'b0}},probe_tag,address[10:2],2'b00};
		assign fetch_data=WRITEBACK && hit && dirty ? cached_data : bus_rdata;
		assign probe_dirty=dirty;
		cons32_dcache #(.RAM_BITS(RAM_BITS)) cache (
			.clk,.reset,.lookup_addr(lookup),.fill(allocate),.write_local(store_hit),
			.write_addr(store_hit ? address : bus_addr),
			.write_data(store_hit ? payload : bus_command==2 ? bus_wdata : bus_rdata),
			.clean((clean && !store_word) || probe_clean),.invalidate(external_write || partial),
			.invalidate_line(external_write && snoop_line),.hit,.dirty,.any_dirty(cache_dirty),
			.data(cached_data),.victim_tag(probe_tag),.probe_mask,.probe_data);
	end else begin : uncached_data
		assign {response_valid,response_data}=0;
		assign {data_hit,store_hit,replace_dirty,cache_dirty,probe_dirty}=0;
		assign {cached_data,local_addr,victim_addr,probe_tag,probe_data,probe_mask}=0;
		assign fetch_data=bus_rdata;
	end endgenerate
	// Reassemble aligned words and merge every matching dirty word.
	// A partial CSC hit, ROM or scalar test port never installs an
	// unverified neighbour. The requested word is always present on success.
	wire [1:0] selected=bus_addr[3:2];
	assign refill_mask=bus_mask | (4'b1<<selected) | (WRITEBACK ? probe_mask : 4'b0);
	wire [127:0] swapped={bus_extra,bus_rdata};
	genvar i;
	generate for (i=0;i<4;i++) begin : instruction_word
		wire [31:0] from_bus=i==selected ? bus_rdata : i==0 ?
			swapped[32*selected+:32] : swapped[32*i+:32];
		assign refill_data[32*i+:32]=WRITEBACK && probe_mask[i] ? probe_data[32*i+:32] : from_bus;
	end endgenerate
endmodule
