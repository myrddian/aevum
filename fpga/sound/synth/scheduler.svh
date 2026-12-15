// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// RAM reads start at age 80. Every issue in a group visits a different
	// lane. The eight idle cycles drain all writes before a section switch.
	wire issue = mode==RUNNING && section!=DONE && gap==0 && !tick;
	wire change_mix = section==FX && gap==3;
	wire [9:0] body_end = {1'b0,length}+controls;
	wire [9:0] end_code = body_end+{1'b0,effects};
	wire [8:0] next_pc = pc+1'b1;
	wire last_lane = voice[1:0]==3;
	wire [5:0] next_voice = {1'b0,voice}+1'b1;
	wire last_group = next_voice==voices;

	always_ff @(posedge clk) begin
		if (reset || boot || launch) age <= 0;
		else if (!(&age)) age <= age+1'b1;
		if (reset || boot) ring <= 0;
		else if (launch && mode==RUNNING) ring <= ring+15'd2;
		if (reset || tick) begin
			section <= DONE;
			issues <= 0;
			valid <= 0;
			gap <= 0;
		end else begin
			valid <= issue;
			part <= section;
			word_pc <= pc;
			who <= voice;
			first <= section==BODY ? pc==0 :
				(pc-(section==CTRL ? length : body_end[8:0]))<4;
			if (mode==RUNNING && age==79) begin
				section <= controls==0 ? BODY : CTRL;
				voice <= 0;
				pc <= controls==0 ? 9'd0 : length;
			end else if (gap!=0) gap <= gap-1'b1;
			else if (issue) begin
				issues <= issues+1'b1;
				voice <= {voice[4:2],voice[1:0]+2'd1};
				if (section==BODY) begin
					if (last_lane) begin
						pc <= next_pc;
						if (next_pc==length) begin
							pc <= 0;
							voice <= next_voice[4:0];
							if (last_group) begin
								section <= effects==0 ? DONE : FX;
								voice <= 0;
								pc <= body_end[8:0];
								gap <= 8;
							end
						end
					end
				end else begin
					pc <= next_pc;
					if (section==CTRL && next_pc==body_end[8:0]) begin
						section <= BODY;
						pc <= 0;
						gap <= 8;
					end
					if (section==FX && next_pc==end_code[8:0]) section <= DONE;
				end
			end
		end
	end

	always_comb begin
		reason = 0;
		case (op_id)
			0: if (instruction[25:0]!=0) reason = 1;
			1,19: ;
			2,3,4,18,23,27,30,31,32,34: begin
				if (op_id==4) begin
					if (instruction[25:23]!=0 || instruction[19:17]!=0) reason = 1;
				end else if (op_id==18 || op_id==30) begin
					if (instruction[19:17]!=0) reason = 1;
				end else if (instruction[22:17]!=0) reason = 1;
				case (op_id)
					18,23: if (imm!=0) reason = 1;
					27,34: if (imm>1) reason = 1;
					30: if (imm>15) reason = 1;
					31: if (imm>63) reason = 1;
					32: if (imm>32767) reason = 1;
					default: ;
				endcase
			end
			5,6,7,8,12,14,24: if (imm!=0) reason = 1;
			9,10: if (instruction[19:17]!=0 || imm>23) reason = 1;
			11,15,16,25,26: if (instruction[25:23]!=0 || imm!=0) reason = 1;
			13: if (instruction[19:0]!=0) reason = 1;
			17: if (instruction[22:0]!=0) reason = 1;
			20,21,22: if (instruction[25:23]!=0 || instruction[19:0]!=0) reason = 1;
			28,29: if (instruction[25:14]!=0) reason = 1;
			33: if (instruction[25:23]!=0 || instruction[19:15]!=0) reason = 1;
			default: reason = 1;
		endcase
		if (!extended && op_id>=25) reason = 1;
		if (reason==0) begin
			if (part==CTRL && op_id>=20 && op_id<=22) reason = 2;
			if (op_id>=32 && part!=FX) reason = 2;
			if (op_id==31 && part==CTRL) reason = 2;
			if (op_id==2 && imm>(in_body ? 17'(local_mask) : 17'd255)) reason = 2;
			if ((op_id==3 || op_id==4) && imm>(in_body ? 17'(local_mask) : 17'd15)) reason = 2;
			if (fused && (imm[5:0]>(in_body ? local_mask : 6'd15) ||
				(in_body && pi>{2'd0,local_mask}))) reason = 2;
			if (instruction[25:23]==0) case (op_id)
				0,4,11,15,16,20,21,22,25,26,28,29,33: ;
				default: reason = 2;
			endcase
		end
	end
	always_ff @(posedge clk) begin
		if (reset || tick) failure <= 0;
		else if (execute && failure==0 && reason!=0)
			failure <= {word_pc[8],who,word_pc[7:0],reason};
	end

	// One upload port. Program, defaults and wave storage are read-only during RUN.
	(* ramstyle="M10K" *) logic [31:0] code [0:511];
	(* ramstyle="M10K" *) logic [23:0] initial_p [0:255], params [0:255], state_ram [0:511];
	wire [13:0] code_end = extended ? 14'd512 : 14'd256;
	wire [13:0] wave_start = code_end+14'd256;
	wire wave_wr = image_wr && cursor>=wave_start;
	wire [12:0] wave_pos = cursor[12:0]-wave_start[12:0];
	wire initializing = mode==PRIME && age<512;
	wire copy_param = mode==PRIME && age>=1 && age<=256;
	wire edit_param = mode==RUNNING && age>=16 && age<80 && age[0] && slot<edits;
	wire [7:0] previous = age[7:0]-1'b1;
	logic signed [23:0] pval, sval;
	always_ff @(posedge clk) begin
		if (image_wr && cursor<code_end) code[cursor[8:0]] <= bus_data;
		instruction <= code[pc];
		if (image_wr && cursor>=code_end && cursor<wave_start)
			initial_p[cursor[7:0]] <= bus_data[23:0];
		defaults_q <= {8'd0,initial_p[age[7:0]]};
		if (copy_param || edit_param)
			params[copy_param ? previous : edit_q[31:24]] <=
				copy_param ? defaults_q[23:0] : edit_q[23:0];
		pval <= params[param_index];
	end
