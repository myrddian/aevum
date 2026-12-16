// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// The same code, register and arithmetic ports serve both schedules.
// The arithmetic pipeline freezes as a unit when its result cannot move.
logic v_decode, v_eval, v_output, v_store;
logic v_first, v_last;
logic [2:0] v_rd;
wire v_step = !v_output || out_ready;
wire v_more = v_decode && pc != final_pc;
wire v_issue = vector_mode && v_step && (launch || v_more);
wire v_read = vector_mode && v_step && v_decode;
wire v_run = vector_mode && v_step && v_eval;
wire v_write = vector_mode && v_step && v_store;
wire v_new = v_decode && pc == 0;
wire v_cmp = aop >= 13 && aop <= 16;
wire v_produce = v_eval && !v_last && aop != 0 && !v_cmp;
// Execution uses registered stage ownership. New issues may change the
// combinational launch mode before the current writeback has retired.
wire [3:0] condition = x_valid ? x_predicate : v_eval && v_first ? 4'hf : predicate;

always_ff @(posedge clk) begin
	if (reset || !vector_mode) begin
		v_decode <= 0;
		v_eval <= 0;
		v_output <= 0;
		v_store <= 0;
	end else if (v_step) begin
		v_decode <= v_issue;
		v_eval <= v_decode;
		v_first <= v_new;
		v_last <= pc == final_pc;
		v_output <= v_eval && v_last;
		v_store <= v_produce;
		v_rd <= alu[25:23];
	end
end

// Resolve the source before reading RAM. The preceding instruction is
// in evaluation and the instruction before it writes on this read edge.
localparam logic [2:0] ZERO=0, RAM=1, PREV=2, WB=3, IMM=4;
function automatic logic [2:0] source(input logic [3:0] index);
	begin
		if (vector_mode && v_new) source = ZERO;
		else if (vector_mode && v_produce && {1'b0,alu[25:23]} == index) source = PREV;
		else if (vector_mode && v_store && {1'b0,v_rd} == index) source = WB;
		else source = written[index] ? RAM : ZERO;
	end
endfunction
logic [2:0] sel_a, sel_b;
logic group_operands;
always_ff @(posedge clk) begin
	if (read_regs) begin
		group_operands <= texture_mode;
		sel_a <= source(ra);
		sel_b <= immediate ? IMM : source(rb);
	end
end

function automatic logic [31:0] operand(input logic [2:0] sel,
	input logic [31:0] ram_q, recent, collision);
	case (sel)
		RAM: operand = ram_q;
		PREV: operand = recent;
		WB: operand = collision;
		IMM: operand = {16'd0,alu[15:0]};
		default: operand = 0;
	endcase
endfunction
