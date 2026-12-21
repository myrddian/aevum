// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// A24. Reserve non-overlapping 16 MiB and two 4 MiB aligned physical windows.
// The memory service must order prior writes before a later read on this port.
module vr_ddr_bridge #(
	parameter logic [31:0] VRAM_BASE = 32'h30000000,
	parameter logic [31:0] FB0_BASE = 32'h31000000,
	parameter logic [31:0] FB1_BASE = 32'h31400000,
	parameter logic [20:0] CLEAR_LAST = 21'h1fffff
) (
	`include "ddr_bridge_ports.svh"
);
	typedef enum logic [2:0] {CLEAR, ACCEPT, READING, WRITTEN, REJECT} state_t;
	state_t state;
	logic initialized, cleared;
	logic [20:0] clear_pos;
	logic [3:0] beat;
	logic [1:0] saved_area;
	logic [20:0] saved_base;
	logic bad_packet;
	wire [1:0] area = backend_fwd.area;
	wire [20:0] base = backend_fwd.base;
	wire output_packet = |area || |beat;
	wire [7:0] mask = backend_fwd.mask;
	wire malformed = output_packet ?
		(!backend_fwd.write || area == 0 || area == 3 || mask != 8'hff ||
		 |base[3:0] || base >= 21'd393216 ||
		 ((|beat) && (area != saved_area || base != saved_base))) :
		(!backend_fwd.write && |base[3:0]);
	wire [28:0] physical = area == 0 ? {VRAM_BASE[31:24],base} :
		{area == 1 ? FB0_BASE[31:22] : FB1_BASE[31:22],base[18:4],beat};
	// The bridge has to run the VRAM clear before system startup can
	// complete. Arm it locally one clock after reset releases. Assertion
	// cancels the pins immediately, even during a stalled transfer.
	logic armed;
	always_ff @(posedge clk or posedge reset)
		if (reset) armed <= 0;
		else armed <= 1;

	// One registered command keeps the fabric and blitter logic off the HPS
	// port pins. RD and WE still rise only while the port is not busy.
	logic held;
	logic [28:0] held_addr;
	logic [63:0] held_data;
	logic [7:0] held_mask;
	logic held_write;
	wire taken = armed && held && !ddram_rev.DDRAM_BUSY;
	wire ready = armed && (!held || taken);
	wire accept = state == ACCEPT && ready && backend_fwd.send;
	wire transfer = accept && !malformed && !bad_packet;
	wire clearing = state == CLEAR && ready && !cleared;
	always_ff @(posedge clk) begin
		if (reset)
			held <= 0;
		else if (clearing || transfer)
			held <= 1;
		else if (taken)
			held <= 0;
		if (clearing || transfer) begin
			held_addr <= clearing ? {VRAM_BASE[31:24],clear_pos} : physical;
			held_data <= clearing ? 64'b0 : backend_fwd.data;
			held_mask <= clearing || !backend_fwd.write ? 8'hff : mask;
			held_write <= clearing || backend_fwd.write;
		end
	end
	assign ddram_fwd.DDRAM_CLK = clk;
	assign ddram_fwd.DDRAM_ADDR = held_addr;
	assign ddram_fwd.DDRAM_BURSTCNT = held_write ? 8'd1 : 8'd16;
	assign ddram_fwd.DDRAM_DIN = held_data;
	assign ddram_fwd.DDRAM_BE = held_mask;
	assign ddram_fwd.DDRAM_WE = taken && held_write;
	assign ddram_fwd.DDRAM_RD = taken && !held_write;
	assign startup_fwd.initialized = initialized && armed;
	assign backend_rev.ready = ready && state == ACCEPT;
	assign backend_rev.data = ddram_rev.DDRAM_DOUT;
	assign backend_rev.beat = armed && state == READING && ddram_rev.DDRAM_DOUT_READY;
	// One registered reply per write the port accepted or complete XRGB packet.
	// Only a real line request may turn the port around for a read.
	assign backend_rev.written = armed && state == WRITTEN && (!held || taken);
	assign backend_rev.error = armed && state == REJECT;
	always_ff @(posedge clk) begin
		if (reset) begin
			state <= CLEAR;
			clear_pos <= 0;
			cleared <= 0;
			beat <= 0;
			bad_packet <= 0;
			initialized <= 0;
		end else case (state)
			CLEAR: if (clearing) begin
				clear_pos <= clear_pos+1'b1;
				cleared <= clear_pos == CLEAR_LAST;
			end else if (cleared && (!held || taken)) begin
				initialized <= 1;
				state <= ACCEPT;
			end
			ACCEPT: if (accept) begin
				if (beat == 0) begin
					saved_base <= base;
					saved_area <= area;
				end
				if (output_packet && beat != 15) begin
					beat <= beat + 1'b1;
					bad_packet <= bad_packet || malformed;
				end else begin
					beat <= 0;
					bad_packet <= 0;
					if (bad_packet || malformed)
						state <= REJECT;
					else
						state <= backend_fwd.write ? WRITTEN : READING;
				end
			end
			READING: if (ddram_rev.DDRAM_DOUT_READY) begin
				beat <= beat + 1'b1;
				if (beat == 15) state <= ACCEPT;
			end
			WRITTEN: if (!held || taken) state <= ACCEPT;
			REJECT: state <= ACCEPT;
			default: state <= CLEAR;
		endcase
	end
endmodule
