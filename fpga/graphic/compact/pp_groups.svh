// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// R holds its instruction for a cycle when T reads dependent coordinates.
// X uses the same ALUs as the general path. W owns both write ports.
logic x_valid, w_valid;
logic [31:0] w_alu;
logic [3:0] x_fd, w_fd, w_rd;
logic x_tex, w_tex;
logic [3:0] flags [0:CONTEXTS-1];
logic [15:0] defined_regs [0:CONTEXTS-1], from_tex [0:CONTEXTS-1];
logic [1:0] nesting [0:CONTEXTS-1];
logic [15:0] outer_loop [0:CONTEXTS-1], inner_loop [0:CONTEXTS-1];
logic [31:0] x_sample, w_sample;
logic [3:0] w_mask;
logic [131:0] results [0:CONTEXTS-1];
wire [131:0] oldest_result = results[first_ctx];
wire [3:0] x_predicate = flags[x_id];
wire [5:0] w_op = w_alu[31:26];
wire w_cmp = w_op >= 13 && w_op <= 16;
wire w_write = w_valid && w_op != 0 && w_op < 23 && !w_cmp;
assign w_fetch = w_valid && w_tex;
wire r_read = r_valid && !t_read;
wire [3:0] read_id = t_read ? fetching_slot[4:1] : r_id;
wire [3:0] r_fd = r_selectors[6:3];
wire [7:0] w_pc = group_pc[w_id];
wire [1:0] w_depth = nesting[w_id];
wire [15:0] frame_top = w_depth[1] ? inner_loop[w_id] : outer_loop[w_id];
wire back_edge = w_op == 25 && |frame_top[7:0];
wire [7:0] successor = back_edge ? frame_top[15:8] : w_pc + 8'd1;
wire w_end = w_valid && w_pc == final_pc && !back_edge;
wire ctx_output = complete_group[first_ctx] || trapped[first_ctx];
wire ctx_pop = texture_mode && ctx_output && out_ready && final_result;
(* ramstyle="MLAB, no_rw_check" *) logic tex_at [0:255], independent_at [0:255], control_at [0:255];
logic first_tex, first_control, second_early, third_early;
logic [3:0] prior_fetch, prior_alu;
logic prior_tex, prior_write, prior_control;
wire [3:0] coord_a = {cfg_data[9],cfg_data[16:14]};
wire [3:0] coord_b = {cfg_data[8],cfg_data[13:11]};
wire hazard = (prior_tex && (coord_a == prior_fetch || coord_b == prior_fetch)) ||
	(prior_write && (coord_a == prior_alu || coord_b == prior_alu));
wire early_tex = cfg_data[31:28] == 1 && (!cfg_data[24] || !hazard);
wire skip_tex = cfg_data[31:28] == 1 && !cfg_data[24] && !prior_control && !prior_tex;
(* ramstyle="MLAB, no_rw_check" *) logic skip_at [0:255];
wire [7:0] following = successor + 8'd1;
wire skip_pair = following != final_pc && skip_at[following + 8'd1];
wire [3:0] w_condition;
wire [127:0] w_result;
wire [7:0] selected_pc = group_pc[i_id];

always_ff @(posedge clk) begin
	if (cfg_we && cfg_addr[6:5] == 1) begin
		if (cfg_addr[0]) begin
			prior_write <= cfg_data[31:26] != 0 && cfg_data[31:26] < 23 &&
				!(cfg_data[31:26] >= 13 && cfg_data[31:26] <= 16);
			prior_alu <= {load_selectors[2],cfg_data[25:23]};
			prior_control <= cfg_data[31:26] == 24 || cfg_data[31:26] == 25;
			control_at[load_pc] <= cfg_data[31:26] == 24 || cfg_data[31:26] == 25;
			if (load_pc == 0) first_control <= cfg_data[31:26] == 24 || cfg_data[31:26] == 25;
		end else begin
			if (load_pc == 0) first_tex <= cfg_data[31:28] == 1;
			prior_tex <= cfg_data[31:28] == 1;
			prior_fetch <= {cfg_data[10],cfg_data[27:25]};
			if (load_pc == 1) second_early <= early_tex;
			if (load_pc == 2) third_early <= skip_tex;
			tex_at[load_pc] <= cfg_data[31:28] == 1;
			independent_at[load_pc] <= early_tex;
			skip_at[load_pc] <= skip_tex;
		end
	end
	if (i_start) r_id <= i_id;
	if (r_read) begin
		x_id <= r_id;
		x_tex <= wants[r_id];
		x_fd <= r_fd;
		x_sample <= sample_data[r_slot];
	end
	if (x_valid) begin
		w_id <= x_id;
		w_alu <= alu;
		w_fd <= x_fd;
		w_rd <= {alu_high[2],alu[25:23]};
		w_tex <= x_tex;
		w_sample <= x_sample;
		w_mask <= exec_mask & (aop == 26 ? 4'hf : x_predicate);
	end
	if (reset || !texture_mode) begin
		r_valid <= 0;
		x_valid <= 0;
		w_valid <= 0;
	end else begin
		if (!t_read || !r_valid) r_valid <= i_start;
		x_valid <= r_read;
		w_valid <= x_valid;
	end
end

task automatic retire_pair;
	begin
		busy[w_id] <= 0;
		group_pc[w_id] <= successor;
		wants[w_id] <= tex_at[successor];
		ahead[w_id] <= successor != final_pc && !control_at[successor] &&
			(independent_at[following] || skip_pair);
		distant[w_id] <= skip_pair;
		if (w_end) begin
			complete_group[w_id] <= 1;
			results[w_id] <= {w_mask,w_result};
		end
		if (w_cmp) flags[w_id] <= w_condition;
		if (w_tex) begin
			current_slot[w_id] <= ~current_slot[w_id];
			defined_regs[w_id][w_fd] <= 1;
			from_tex[w_id][w_fd] <= 1;
		end
		if (w_write) begin
			defined_regs[w_id][w_rd] <= 1;
			from_tex[w_id][w_rd] <= 0;
		end
		if (w_op == 24) begin
			if (w_depth == 0) outer_loop[w_id] <= {successor,w_alu[7:0]};
			else inner_loop[w_id] <= {successor,w_alu[7:0]};
			nesting[w_id] <= w_depth + 1'b1;
		end else if (w_op == 25) begin
			if (!back_edge) nesting[w_id] <= w_depth - 1'b1;
			else if (w_depth[1]) inner_loop[w_id] <= frame_top - 1'b1;
			else outer_loop[w_id] <= frame_top - 1'b1;
		end
	end
endtask

always_ff @(posedge clk) begin
	if (reset || !texture_mode) begin
		live <= 0;
		busy <= 0;
		trapped <= 0;
		complete_group <= 0;
		next_ctx <= 0;
		first_ctx <= 0;
	end else begin
		if (admit) begin
			live[next_ctx] <= 1;
			group_pc[next_ctx] <= 0;
			location[next_ctx] <= {group_x,row_y,active};
			current_slot[next_ctx] <= 0;
			wants[next_ctx] <= first_tex;
			ahead[next_ctx] <= (|pc_high || |last_pc) && !first_control &&
				(second_early || ((|pc_high || last_pc > 1) && third_early));
			distant[next_ctx] <= (|pc_high || last_pc > 1) && third_early;
			defined_regs[next_ctx] <= 0;
			nesting[next_ctx] <= 0;
			flags[next_ctx] <= 15;
			next_ctx <= next_ctx == CONTEXTS-1 ? 0 : next_ctx + 1'b1;
		end
		if (i_start) busy[i_id] <= 1;
		if (w_valid) retire_pair();
		if (rsp_valid && rsp_fault) trapped[fault_id] <= 1;
		if (ctx_pop) begin
			live[first_ctx] <= 0;
			complete_group[first_ctx] <= 0;
			first_ctx <= first_ctx == CONTEXTS-1 ? 0 : first_ctx + 1'b1;
		end
	end
end
