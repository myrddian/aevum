// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// One packed 8-bit raster in VRAM. The scanout unit owns the base address,
// burst reader and XRGB writer. Only the palette changes between rows.
module linear_display (
	`include "compose_ports.svh"
);
	typedef enum logic [3:0] {IDLE,VIEW,RESERVE,HEADER,VALUE,PIXELS,DRAIN,FAULT} state_t;
	state_t state;
	logic resolution,format,wide,direct,copper_on;
	logic [9:0] target,row;
	logic [19:0] offset;
	logic [10:0] remaining;
	wire change=compose_bus_fwd.commit_io && host_fwd.word_index==4096 && host_fwd.be[0];
	wire next_resolution=change ? write_data_fwd.data[0] : resolution;
	// RASTER bits 2:1 = 1 select the true-colour raster (ADR 0071). Values above 3 are refused.
	wire next_format=change ? write_data_fwd.data[1] : format;
	wire restart=state==RESERVE && scan_fwd.available;
	wire [31:0] moved=moves_rev.out_data;
	assign compose_bus_rev_initialized=!reset;
	assign compose_bus_rev_data=host_fwd.word_index==4096 ? {30'd0,format,resolution} : 0;
	assign picture_fwd.busy=state!=IDLE && state!=FAULT;
	assign picture_fwd.fault=state==FAULT;
	assign picture_fwd.direct=direct;
	assign scan_begin_fwd.wide=wide;
	assign scan_begin_fwd.direct=direct;
	assign scan_begin_fwd.restart=restart;
	assign scan_begin_fwd.cancel=state==FAULT;
	assign moves_fwd.restart=restart;
	assign moves_fwd.out_ready=state==HEADER || state==VALUE;
	assign state_word_fwd.valid=state==VALUE && moves_rev.out_valid && target[9:8]==1;
	assign state_word_fwd.target=target;
	assign state_word_fwd.data=moved;

	// Credit covers the outstanding SRAM response as well as queued indices.
	// Idle between rows until the last index has actually entered the palette.
	logic [2:0] issued,received,sent;
	logic [7:0] fifo[0:3];
	assign indexed_fwd.valid=state==PIXELS && remaining!=0 && (issued-sent)<3'd4;
	assign indexed_fwd.raster_offset=offset;
	assign colour_fwd.valid=state==PIXELS && sent!=received;
	assign colour_fwd.entry=fifo[sent[1:0]];
	assign colour_fwd.copper=copper_on;
	wire push=indexed_fwd.valid && indexed_rev.ready;
	wire pop=colour_fwd.valid && colour_rev.ready;
	wire unexpected=indexed_rev.done && (state!=PIXELS || received==issued);
	always_ff @(posedge clk) begin
		if(reset) begin
			state<=IDLE; resolution<=0; format<=0; wide<=0; direct<=0; copper_on<=0;
			offset<=0; issued<=0; received<=0; sent<=0;
			target<=0; row<=0; remaining<=0;
		end else if(scan_fwd.fault || unexpected) state<=FAULT;
		else begin
			resolution<=next_resolution;
			format<=next_format;
			case(state)
				IDLE: if(blank_fwd.vblank) begin
					 state<=VIEW;
					wide<=next_resolution;
					direct<=next_format;
					if(apply_fwd.apply) copper_on<=enabled_fwd.enabled;
				end
				VIEW: if(view_fwd.valid) state<=RESERVE;
				RESERVE: if(scan_fwd.available) begin
					// The scaler reads a true-colour page itself. Wait for its switch.
					offset<=0; row<=0; state<=direct ? DRAIN : HEADER;
				end
				HEADER: if(moves_rev.out_valid) begin
					target<=moved[9:0];
					if(moved==32'h3ff) begin
						remaining<=wide ? 11'd1024 : 11'd640;
						state<=PIXELS;
					end else state<=VALUE;
				end
				VALUE: if(moves_rev.out_valid) state<=HEADER;
				PIXELS: begin
					if(push) begin
						offset<=offset+1'b1; remaining<=remaining-1'b1; issued<=issued+1'b1;
					end
					if(indexed_rev.done) begin
						fifo[received[1:0]]<=indexed_rev.raster;
						received<=received+1'b1;
					end
					if(pop) begin
						sent<=sent+1'b1;
						if(remaining==0 && sent+3'd1==issued) begin
							row<=row+1'b1;
							state<=row==(wide ? 10'd767 : 10'd479) ? DRAIN : HEADER;
						end
					end
				end
				DRAIN: if(scan_fwd.done) state<=IDLE;
				default: state<=FAULT;
			endcase
		end
	end
endmodule
