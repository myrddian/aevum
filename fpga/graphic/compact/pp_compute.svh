// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// The CP streams 32-word pages after the PROG header. Program RAM is
// shared across every group. A configuration may only arrive when drained.
logic [3:0] load_page, pc_high;
logic [1:0] format;
logic [1:0] depth;
logic [7:0] body [0:1], repeat_left [0:1];
wire [7:0] load_pc = {load_page,cfg_addr[4:1]};
wire top = !depth[0];
wire entering = next_alu[31:26] == 24;
wire leaving = next_alu[31:26] == 25;
wire control_pair = entering || leaving;
wire again = leaving && |repeat_left[top];
wire [7:0] read_pc = launch ? 8'd0 : again ? body[top] : pc + 8'd1;
wire end_group = pc == final_pc && !again;
always_ff @(posedge clk) begin
	if (reset) begin
		load_page <= 0;
		pc_high <= 0;
		format <= 0;
	end else if (idle && available && cfg_we) begin
		case (cfg_addr)
			28: begin
				load_page <= 0;
				pc_high <= cfg_data[7:4];
			end
			29: format <= cfg_data[1:0];
			63: if (load_page < pc_high) load_page <= load_page + 1'b1;
			default: ;
		endcase
	end
end

// Control pairs retire at decode with no ALU or sample in flight.
// A trailing ENDREP must still retire the group's pending indexed output.
always_ff @(posedge clk) begin
	if (reset || launch)
		depth <= 0;
	else if (handoff && entering) begin
		body[depth[0]] <= pc + 8'd1;
		repeat_left[depth[0]] <= next_alu[7:0];
		depth <= depth + 1'b1;
	end else if (handoff && leaving) begin
		if (again)
			repeat_left[top] <= repeat_left[top] - 1'b1;
		else
			depth <= depth - 1'b1;
	end
end

logic plain_fault;
assign out_fault = texture_mode ? trapped[first_ctx] : plain_fault;
logic [31:0] indexed_data;
logic [3:0] indexed_mask;
logic [1:0] part;
wire [31:0] pairs16 [0:1];
wire [3:0] enables16 [0:1];
wire [31:0] packed8;
wire [1:0] final_part = format == 3 ? 3 : format == 2 ? 1 : 0;
wire final_result = part == final_part || out_fault;
wire finishing = phase == RESULT && out_ready && final_result;
always_ff @(posedge clk) begin
	if (reset || !out_valid)
		part <= 0;
	else if (out_ready)
		part <= final_result ? 0 : part + 1'b1;
end
wire [3:0] lanes = texture_mode ? oldest_result[131:128] : exec_mask;
wire [31:0] element [0:3];
genvar j;
generate for (j=0;j<4;j++) begin : unpack_result
	assign element[j] = texture_mode ? oldest_result[32*j+:32] : arg_a[j];
end endgenerate
genvar half;
generate for (half=0;half<2;half++) begin : pack_half
	assign pairs16[half] = {element[2*half+1][15:0],element[2*half][15:0]};
	assign enables16[half] = {{2{lanes[2*half+1]}},{2{lanes[2*half]}}};
end endgenerate
assign packed8 = {element[3][7:0],element[2][7:0],element[1][7:0],element[0][7:0]};
assign out_data = format == 3 ? element[part] : format == 2 ? pairs16[part[0]] :
	format == 1 || texture_mode ? packed8 : indexed_data;
assign out_mask = format == 3 ? {4{lanes[part]}} : format == 2 ? enables16[part[0]] :
	format == 1 || texture_mode ? lanes : indexed_mask;
