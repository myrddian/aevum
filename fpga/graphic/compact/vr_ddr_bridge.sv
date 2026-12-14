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
	typedef enum logic [2:0] {CLEAR, ACCEPT, READING, FENCE, RETURNING, REJECT, FAILED} state_t;
	state_t state;
	logic initialized;
	logic [20:0] clear_pos;
	logic [3:0] beat;
	logic [28:0] final_addr;
	logic [63:0] final_data;
	logic [7:0] final_mask;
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
	wire ready = !ddram_rev.DDRAM_BUSY && !reset;
	wire accept = state == ACCEPT && ready && backend_fwd.send;
	wire transfer = accept && !malformed && !bad_packet;
	wire complete_read = ddram_rev.DDRAM_DOUT_READY && state == RETURNING;
	wire [7:0] mismatch;
	genvar i;
	generate
		for (i=0; i<8; i=i+1) begin : verify_byte
			assign mismatch[i] = final_mask[i] &&
				ddram_rev.DDRAM_DOUT[i*8+:8] != final_data[i*8+:8];
		end
	endgenerate
	assign ddram_fwd.DDRAM_CLK = clk;
	assign ddram_fwd.DDRAM_ADDR = state == CLEAR ? {VRAM_BASE[31:24],clear_pos} :
								   state == FENCE ? final_addr : physical;
	assign ddram_fwd.DDRAM_BURSTCNT = state == ACCEPT && !backend_fwd.write ? 8'd16 : 8'd1;
	assign ddram_fwd.DDRAM_DIN = state == CLEAR ? 64'b0 : backend_fwd.data;
	assign ddram_fwd.DDRAM_BE = state == CLEAR || state == FENCE || !backend_fwd.write ? 8'hff : mask;
	assign ddram_fwd.DDRAM_WE = (state == CLEAR && ready) || (transfer && backend_fwd.write);
	assign ddram_fwd.DDRAM_RD = (state == FENCE && ready) || (transfer && !backend_fwd.write);
	assign startup_fwd.initialized = initialized && !reset;
	assign backend_rev.ready = ready && state == ACCEPT;
	assign backend_rev.data = ddram_rev.DDRAM_DOUT;
	assign backend_rev.beat = !reset && state == READING && ddram_rev.DDRAM_DOUT_READY;
	assign backend_rev.visible = !reset && initialized && complete_read && !(|mismatch);
	assign backend_rev.error = !reset && (state == REJECT || (initialized && complete_read && |mismatch));
	always_ff @(posedge clk) begin
		if (reset) begin
			state <= CLEAR;
			clear_pos <= 0;
			beat <= 0;
			bad_packet <= 0;
			initialized <= 0;
		end else case (state)
			CLEAR: if (ready) begin
				clear_pos <= clear_pos+1'b1;
				if (clear_pos == CLEAR_LAST) begin
					final_addr <= {VRAM_BASE[31:24],clear_pos};
					final_mask <= 8'hff;
					final_data <= 0;
					state <= FENCE;
				end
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
					else if (backend_fwd.write) begin
						final_addr <= physical;
						final_mask <= mask;
						final_data <= backend_fwd.data;
						state <= FENCE;
					end else
						state <= READING;
				end
			end
			READING: if (ddram_rev.DDRAM_DOUT_READY) begin
				beat <= beat + 1'b1;
				if (beat == 15) state <= ACCEPT;
			end
			FENCE: if (ready) state <= RETURNING;
			RETURNING: if (complete_read) begin
				if (!initialized && |mismatch)
					state <= FAILED;
				else begin
					initialized <= 1;
					state <= ACCEPT;
				end
			end
			REJECT: state <= ACCEPT;
			default: state <= FAILED;
		endcase
	end
endmodule
