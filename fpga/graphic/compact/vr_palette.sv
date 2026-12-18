// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module vr_palette (
	`include "palette_ports.svh"
);
	// Snapshot the old raster colour on its first CPU update after APPLY.
	// A bank flip publishes all its entries together. Unchanged banks share
	// their physical storage between the current and pending palette.
	logic [31:0] live [0:511];
	logic [15:0] selected, pending;
	wire [7:0] entry = load_data[31:24];
	wire [8:0] staged = {~selected[entry[7:4]],entry};
	wire [8:0] current = {selected[h[7:4]],h};
	assign palette_bus_rev.busy = |pending || load_valid;
	always_ff @(posedge clk) begin
		if (reset) begin
			selected <= 0;
			pending <= 0;
		end else if (palette_bus_fwd.discard)
			pending <= 0;
		else if (palette_bus_fwd.publish) begin
			selected <= selected ^ pending;
			pending <= 0;
		end else if (load_valid)
			pending[entry[7:4]] <= 1;
	end
	logic [23:0] rsaved [0:255], rover [0:255];
	logic [255:0] rdirt,rvalid;
	logic [7:0] scrub;
	logic initialized;
	wire [7:0] hn=host_fwd.word_index[7:0];
	wire [7:0] h=initialized ? hn : scrub;
	wire wr_r=initialized && palette_bus_fwd.commit_io && |host_fwd.be;
	wire snap=apply_fwd.apply && enabled_fwd.enabled;
	logic [31:0] old;
	assign palette_bus_rev.data=old;
	assign palette_bus_rev.initialized=initialized;
	function automatic [7:0] scale3(input logic [2:0] n);
		case (n)
			0: scale3=0; 1: scale3=36; 2: scale3=72; 3: scale3=109;
			4: scale3=145; 5: scale3=182; 6: scale3=218; default: scale3=255;
		endcase
	endfunction
	logic [31:0] merged;
	always_comb begin
		merged=old;
		for (integer k=0;k<4;k=k+1)
			if (host_fwd.be[k]) merged[k*8+:8]=write_data_fwd.data[k*8+:8];
	end
	wire [31:0] host_word=initialized ? merged :
		{8'd0,scale3(scrub[7:5]),scale3(scrub[4:2]),{4{scrub[1:0]}}};
	wire [7:0] ti=state_word_fwd.target[7:0];
	wire move_r=state_word_fwd.valid && state_word_fwd.target[9:8]==1;
	always_ff @(posedge clk) begin
		if (load_valid) live[staged] <= {8'd0,load_data[23:0]};
		else if (!initialized || wr_r) live[current] <= host_word;
		old <= live[current];
		if (wr_r && !rdirt[h]) rsaved[h] <= old[23:0];
		if (move_r) rover[ti] <= state_word_fwd.data[23:0];
	end
	wire flush=reset || scan_begin_fwd.restart || scan_begin_fwd.cancel;
	always_ff @(posedge clk) begin
		if (reset) begin
			initialized<=0;
			scrub<=0;
		end else if (!initialized) begin
			initialized<=&scrub;
			scrub<=scrub+8'd1;
		end
		if (reset || snap) rdirt<=0;
		else if (wr_r) rdirt[h]<=1;
		if (flush) begin
			rvalid<=0;
		end else begin
			if (move_r) rvalid[ti]<=1;
		end
	end
	wire [7:0] px=colour_fwd.entry;
	logic [23:0] qr,qr_old,qr_move,bypass;
	logic [1:0] pick;
	logic sending;
	wire advance=(!sending || rgb_rev.ready) && initialized;
	wire ready=advance && !flush;
	assign colour_rev.ready=ready;
	assign rgb_fwd.valid=sending && !flush;
	assign rgb_fwd.rgb=pick==0 ? qr : pick==1 ? qr_old : pick==2 ? qr_move : bypass;
	always_ff @(posedge clk) begin
		if (flush) sending<=0;
		else if (ready) sending<=colour_fwd.valid;
		// Flush kills the valid bit. A coincident RAM result is discarded.
		if (advance && colour_fwd.valid) begin
			qr<=live[{selected[px[7:4]],px}][23:0];
			qr_old<=rsaved[px];
			qr_move<=rover[px];
			pick<=colour_fwd.copper && rvalid[px] ? 2'd2 :
				  colour_fwd.copper && rdirt[px] ? 2'd1 :
				  wr_r && h==px ? 2'd3 : 2'd0;
			bypass<=colour_fwd.copper ? old[23:0] : merged[23:0];
		end
	end
endmodule
