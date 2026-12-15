// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Stage 1 reads two register operands. The per-lane valid masks implement
	// zero at group entry without clearing or multiplexing the RAM arrays.
	(* ramstyle="MLAB, no_rw_check" *) logic signed [23:0] regs_a [0:31], regs_b [0:31];
	logic [31:0] seen;
	logic [3:0] predicates, acc_live;
	wire [1:0] lane = who[1:0];
	wire [2:0] rx = instruction[22:20];
	wire [2:0] ry = instruction[19:17];
	wire signed [23:0] x = !first && seen[{lane,rx}] ? regs_a[{lane,rx}] : 0;
	wire signed [23:0] y = !first && seen[{lane,ry}] ? regs_b[{lane,ry}] : 0;
	wire test_bit = !first && predicates[lane];
	wire [5:0] op = instruction[31:26];
	wire [2:0] dest = instruction[25:23];

	function automatic signed [23:0] clip16(input logic signed [24:0] z);
		return z>32767 ? 24'sd32767 : z< -32768 ? -24'sd32768 : z[23:0];
	endfunction
	function automatic signed [21:0] clip21(input logic signed [26:0] z);
		return z>1048575 ? 22'sd1048575 : z< -1048576 ? -22'sd1048576 : z[21:0];
	endfunction
	function automatic signed [23:0] ramp(input logic signed [23:0] a,b,
		input logic [16:0] k);
		logic signed [24:0] delta;
		logic signed [24:0] inc;
		delta = 25'(b)-25'(a);
		inc = {8'd0,k};
		if (delta>inc) return a+24'(inc);
		if (delta< -inc) return a-24'(inc);
		return b;
	endfunction

	// Two banks supply adjacent samples including slot 511 to 0.
	(* ramstyle="M10K" *) logic signed [15:0] even_wave [0:4095], odd_wave [0:4095];
	(* ramstyle="M10K" *) logic signed [15:0] history [0:32767];
	wire [3:0] bank = op==30 ? imm[3:0] : 0;
	wire [7:0] pair_index = x[23:16];
	wire [14:0] delay_index = ring+imm[14:0];
	wire scrub = mode==PRIME && effects!=0 && !age[15];
	logic signed [15:0] even_q, odd_q, delay_q;
	always_ff @(posedge clk) begin
		if (initializing || (good && op==4))
			state_ram[initializing ? age[8:0] : state_index] <= initializing ? 0 : x;
		sval <= state_ram[state_index];
		if (wave_wr && !wave_pos[0]) even_wave[wave_pos[12:1]] <= bus_data[15:0];
		if (wave_wr && wave_pos[0]) odd_wave[wave_pos[12:1]] <= bus_data[15:0];
		even_q <= even_wave[{bank,pair_index+8'(x[15])}];
		odd_q <= odd_wave[{bank,pair_index}];
		if (scrub || (good && op==33))
			history[scrub ? age[14:0] : delay_index] <= scrub ? 0 : x[15:0];
		delay_q <= history[delay_index];
	end

	logic [5:0] op2, op3;
	logic [4:0] dst2, dst3;
	logic valid2, valid3, odd2, shift2, shift3;
	logic signed [23:0] x2, y2, fast2, simple3;
	logic signed [21:0] dry0, dry1;
	logic signed [26:0] sum_l, sum_r, sum_s;
	logic [16:0] k2;
	always_ff @(posedge clk) begin
		valid2 <= good;
		op2 <= op;
		dst2 <= {lane,dest};
		x2 <= x;
		y2 <= y;
		k2 <= imm;
		odd2 <= x[15];
		shift2 <= imm[0];
		case (op)
			1: fast2 <= {instruction[22],instruction[22:0]};
			5: fast2 <= x+y;
			6: fast2 <= x-y;
			7: fast2 <= x & y;
			8: fast2 <= x ^ y;
			12: fast2 <= test_bit ? x : y;
			13: fast2 <= clip16(25'(x));
			23: fast2 <= {19'b0,who};
			24: fast2 <= x | y;
			34: fast2 <= imm[0] ? 24'(dry1) : 24'(dry0);
			default: fast2 <= 0;
		endcase
	end

	// Stage 2 pairs a state and parameter read, or interpolates with
	// the same multiplier. Factory mode owns it exclusively during its scan.
	wire signed [15:0] sample0 = odd2 ? odd_q : even_q;
	wire signed [15:0] sample1 = odd2 ? even_q : odd_q;
	logic signed [23:0] mx,my;
	always_comb begin
		mx = 24'($signed(x2[15:0]));
		my = 24'($signed(y2[15:0]));
		case (op2)
			25,26: begin
				mx = x2;
				my = y2;
			end
			28,29: begin
				mx = sval;
				my = pval;
			end
			30: begin
				mx = 24'(sample1)-24'(sample0);
				my = {10'd0,x2[14:1]};
			end
			default: ;
		endcase
		if (mode==FACTORY) begin
			mx = 24'(fx_sample);
			my = {16'd0,factor};
		end
	end
	assign product = mx*my;
	logic signed [47:0] product3;
	always_ff @(posedge clk) begin
		valid3 <= valid2;
		dst3 <= dst2;
		op3 <= op2;
		shift3 <= shift2;
		product3 <= product;
		case (op2)
			2: simple3 <= pval;
			3,31: simple3 <= sval;
			9: simple3 <= x2<<k2[4:0];
			10: simple3 <= x2>>>k2[4:0];
			18,30: simple3 <= 24'(sample0);
			19: simple3 <= ramp(x2,y2,k2);
			32: simple3 <= 24'(delay_q);
			default: simple3 <= fast2;
		endcase
	end

	// Stage 3. An accumulator update and a register destination are
	// mutually exclusive. No dynamic stalls or multiported CPU access.
	(* ramstyle="MLAB, no_rw_check" *) logic signed [55:0] accum [0:3];
	wire [1:0] retiring = dst3[4:3];
	wire signed [55:0] old_a = acc_live[retiring] ? accum[retiring] : 0;
	wire narrow = op3==15 || op3==16;
	wire mac = op3==16 || op3==26 || op3==29;
	wire set_a = narrow || op3==25 || op3==26 || op3==28 || op3==29;
	wire signed [56:0] raw = (mac ? 57'(old_a) : 57'sd0)+57'(product3);
	logic signed [55:0] new_a;
	always_comb begin
		if (narrow && raw>57'sh7fffffffff) new_a = 56'sh7fffffffff;
		else if (narrow && raw< -57'sh8000000000) new_a = -56'sh8000000000;
		else if (raw[56]!=raw[55]) new_a = {raw[56],{55{raw[55]}}};
		else new_a = raw[55:0];
	end
	wire signed [55:0] source = op3==14 || op3==30 ? 56'(product3) : old_a;
	wire signed [56:0] rounding = op3==30 ? 57'sd8192 : op3!=27 ? 57'sd16384 :
		shift3 ? 57'sd4194304 : 57'sd2097152;
	wire signed [56:0] rounded = 57'(source)+rounding-57'(source[55]);
	wire signed [56:0] scaled_wide = shift3 ? rounded>>>23 : rounded>>>22;
	wire signed [56:0] scaled_short = rounded>>>15;
	logic signed [23:0] result;
	always_comb begin
		case (op3)
			14,17: result = scaled_short>32767 ? 24'sd32767 :
				scaled_short< -32768 ? -24'sd32768 : scaled_short[23:0];
			27: result = scaled_wide>8388607 ? 24'sh7fffff :
				scaled_wide< -8388608 ? 24'sh800000 : scaled_wide[23:0];
			30: result = simple3+rounded[37:14];
			default: result = simple3;
		endcase
	end

	always_ff @(posedge clk) begin
		if (good && first) begin
			seen[{lane,3'd0} +: 8] <= 0;
			acc_live[lane] <= 0;
			predicates[lane] <= 0;
		end
		if (good && op==11) predicates[lane] <= x<y;
		if (valid3 && mode==RUNNING && dst3[2:0]!=0) begin
			regs_a[dst3] <= result;
			regs_b[dst3] <= result;
			seen[dst3] <= 1;
		end
		if (valid3 && mode==RUNNING && set_a) begin
			accum[retiring] <= new_a;
			acc_live[retiring] <= 1;
		end
	end

	wire signed [26:0] contribution = 27'($signed(x[15:0]));
	always_ff @(posedge clk) begin
		if (change_mix) begin
			dry0 <= clip21(sum_l);
			dry1 <= clip21(sum_r);
		end
		if (tick || reset || change_mix) begin
			sum_l <= 0;
			sum_r <= 0;
		end else if (good && ! (part==CTRL)) begin
			if (op==20) sum_l <= sum_l+contribution;
			if (op==21) sum_r <= sum_r+contribution;
		end
		if (tick || reset) sum_s <= 0;
		else if (good && part!=CTRL && op==22) sum_s <= sum_s+contribution;
	end
	assign left = !live ? 0 : mode==FACTORY ? fl : mode==RUNNING ? clip21(sum_l) : 0;
	assign right = !live ? 0 : mode==FACTORY ? fr : mode==RUNNING ? clip21(sum_r) : 0;
	assign send = !live ? 0 : mode==FACTORY ? fs : mode==RUNNING ? clip21(sum_s) : 0;
