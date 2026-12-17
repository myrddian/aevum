// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// PP side of the synchronous issue bus. No transparent path in either
// direction. A stalled head can absorb one further transfer into spare.
module pp_issue_port (
	input wire clk, reset, stop, config_window, consume,
	input v2_review_pkg::issue_fwd_t issue,
	input wire [7:0] decode,
	output wire credit,
	output v2_review_pkg::issue_fwd_t head,
	output logic [7:0] decoded
);
	v2_review_pkg::issue_fwd_t spare;
	logic [7:0] spare_decode;
	logic halted, ack;
	wire enabled = !reset && !halted && !stop;
	wire config_word = issue.op == 0;
	wire posted = issue.op == 1 || issue.op == 2;
	assign credit = enabled && (config_word ? ack : posted && !spare.valid);

	// CONFIG is held by the sender until acknowledged. Reserve it only
	// while quiescent. Never replay it during the acknowledgement cycle.
	wire reserve = config_word && config_window && !head.valid && !ack;
	wire receive = issue.valid && (reserve || (posted && credit));
	always_ff @(posedge clk) begin
		if (reset || stop) begin
			halted <= !reset;
			ack <= 0;
			head <= '0;
			spare <= '0;
		end else if (!halted) begin
			ack <= consume && head.op == 0;
			if (consume && spare.valid) begin
				head <= spare;
				decoded <= spare_decode;
				spare.valid <= 0;
			end else if (receive && (consume || !head.valid)) begin
				head <= issue;
				decoded <= decode;
			end else if (receive) begin
				spare <= issue;
				spare_decode <= decode;
			end else if (consume)
				head.valid <= 0;
		end
	end
endmodule
