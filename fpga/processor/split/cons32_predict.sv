// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Decode-time prediction. The architectural return address is always
// checked by the caller. Only resolved control transfers change state.
module cons32_predict (
	input wire clk, reset,
	input wire [31:0] pc,
	input wire [7:0] opcode,
	input wire wide,
	input wire [31:0] target,
	input wire resolve,
	input wire [31:0] resolved_pc,
	input wire [7:0] resolved_opcode,
	input wire resolved_wide, taken, clear_stack,
	output logic [31:0] next_pc
);
	localparam [7:0] JMP='h0e, JZ='h0f, CALL='h10, RET='h11, CALLI='h2e, EI_RET='h51;
	logic [255:0] high, low;
	wire [7:0] update=resolved_pc[8:1];
	wire [1:0] old_count={high[update],low[update]};
	logic [31:0] returns[8];
	logic [2:0] head;
	logic [3:0] depth;
	wire [31:0] sequential=pc+(wide ? 32'd6 : 32'd2);

	always_comb begin
		next_pc=sequential;
		case (opcode)
			JMP,CALL: next_pc=target;
			JZ: if (high[pc[8:1]]) next_pc=target;
			RET,EI_RET: if (depth!=0) next_pc=returns[head-3'd1];
			default: ;
		endcase
	end

	always_ff @(posedge clk) begin
		if (reset) begin
			high<='0;
			low<='1;
		end else if (resolve && resolved_opcode==JZ) begin
			if (taken && old_count!=3)
				{high[update],low[update]}<=old_count+2'd1;
			if (!taken && old_count!=0)
				{high[update],low[update]}<=old_count-2'd1;
		end
		if (reset || clear_stack) begin
			head<=0;
			depth<=0;
		end else if (resolve) case (resolved_opcode)
			CALL,CALLI: begin
				returns[head]<=resolved_pc+(resolved_wide ? 32'd6 : 32'd2);
				head<=head+3'd1;
				if (depth!=8) depth<=depth+4'd1;
			end
			RET,EI_RET: if (depth!=0) begin
				head<=head-3'd1;
				depth<=depth-4'd1;
			end
			default: ;
		endcase
	end
endmodule
