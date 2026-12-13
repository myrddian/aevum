// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_input_fifo (
	input logic clk, reset, pop, push,
	input logic [31:0] event_word,
	output wire [31:0] front,
	output logic [5:0] count,
	output logic [31:0] dropped,
	output wire level_irq
);
	(* ramstyle = "MLAB, no_rw_check" *) logic [31:0] words [32];
	logic [4:0] head, tail;
	wire take = pop && count != 0;
	wire accept = push && (count != 32 || take);
	assign front = count != 0 ? words[head] : 0;
	// A host edge appends after the guest transaction. The next guest tick observes its level.
	assign level_irq = count > {5'd0,take};
	always_ff @(posedge clk) begin
		if (reset) begin
			head <= 0;
			tail <= 0;
			count <= 0;
			dropped <= 0;
		end else begin
			if (take) head <= head + 1'b1;
			if (accept) begin
				words[tail] <= event_word;
				tail <= tail + 1'b1;
			end
			if (accept != take) count <= accept ? count + 1'b1 : count - 1'b1;
			if (push && !accept && dropped != '1) dropped <= dropped + 1'b1;
		end
	end
endmodule
