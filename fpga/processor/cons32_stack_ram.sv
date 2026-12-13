// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Broadcast each slot write to the read-port copies. Reads settle before the retirement edge.
(* altera_attribute = "-name ALLOW_ANY_RAM_SIZE_FOR_RECOGNITION ON" *)
module cons32_stack_ram (
	input logic clk, write_enable, snoop_pending,
	input logic [5:0] write_addr, pending_slot, read_addr,
	input logic [31:0] write_data, pending_data,
	output logic [31:0] read_data
);
	(* ramstyle = "MLAB, no_rw_check" *) logic [31:0] entries [0:63];
	always_ff @(posedge clk) begin
		if (write_enable) entries[write_addr] <= write_data;
	end
	wire [31:0] stored_word = entries[read_addr];
	assign read_data = snoop_pending && read_addr == pending_slot ? pending_data : stored_word;
endmodule
