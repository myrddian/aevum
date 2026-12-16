// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// The two write ports can retire a sample and a full-width ALU result
// together. Register metadata selects the youngest committed definition.
wire [31:0] qa, qb;
logic [31:0] collision;
wire [7:0] ba = fetch_a[k*8+:8];
wire [7:0] bb = fetch_b[k*8+:8];
pp_banks registers (
	.clk,.write(store_fetch || store_alu || v_write || w_write),.read_en(read_regs),
	.address({texture_mode ? w_id : 4'd0,wr}),.read_a,.read_b,.data(wr_data),.qa,.qb
);
wire [15:0] known = defined_regs[read_id];
wire [15:0] bytes = from_tex[read_id];
wire forward_a = r_read && wants[r_id] && r_fd == ra;
wire forward_b = r_read && wants[r_id] && r_fd == rb;
logic [2:0] src_a, src_b;
always_ff @(posedge clk) begin
	if (v_write) collision <= value[k];
	if (read_regs) begin
		src_a <= forward_a ? 3'd5 : !known[ra] ? ZERO : bytes[ra] ? 3'd6 : RAM;
		src_b <= immediate ? IMM : forward_b ? 3'd5 : !known[rb] ? ZERO : bytes[rb] ? 3'd6 : RAM;
	end
end
wire [2:0] choose_a = group_operands ? src_a : sel_a;
wire [2:0] choose_b = group_operands ? src_b : sel_b;
assign arg_a[k] = choose_a == 5 ? {24'd0,x_sample[k*8+:8]} :
	choose_a == 6 ? {24'd0,ba} : operand(choose_a,qa,value[k],collision);
assign arg_b[k] = choose_b == 5 ? {24'd0,x_sample[k*8+:8]} :
	choose_b == 6 ? {24'd0,bb} : operand(choose_b,qb,value[k],collision);
