// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Combinational contract for configuration addresses. No sequencer state.
package v2_config_pkg;
	typedef enum logic [1:0] {RESERVED, DIRECT, SURFACE, REMAP} destination_t;
	function automatic destination_t destination(input logic [8:0] addr);
		if (addr < 28 || (addr >= 32 && addr <= 63))
			destination = DIRECT;
		else if (addr >= 64 && addr <= 95)
			destination = SURFACE;
		else if (addr >= 256)
			destination = REMAP;
		else
			destination = RESERVED;
	endfunction
	function automatic logic [6:0] pp_shape_addr(input logic [2:0] slot);
		pp_shape_addr = {3'b100,slot,1'b0};
	endfunction
	function automatic logic [31:0] shape_word(input logic [31:0] size);
		shape_word = {4'd0,size[27:16]-12'd1,4'd0,size[11:0]-12'd1};
	endfunction
	// A25 uses bit 26 for the high stride bit. Zero for validated A24 inputs.
	function automatic logic [31:0] layout_word(input logic [31:0] size,
												 input logic [31:0] stride,
												 input logic [31:0] flags);
		logic [24:0] pitch;
		begin
			pitch = size[31:16] == 16'd1 ? 25'd0 : stride[24:0];
			layout_word = {5'd0,pitch[24],flags[8],flags[2:0]==3'd3,pitch[23:0]};
		end
	endfunction
endpackage
