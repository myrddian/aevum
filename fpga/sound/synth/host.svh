// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Structural validation runs on the setup word only. Code is checked at issue.
	wire [5:0] new_v = {1'b0,shape_word[12:8]}+1'b1;
	wire [8:0] new_l = {1'b0,shape_word[7:0]}+1'b1;
	wire [9:0] new_c = {shape_word[23:16],2'b00};
	wire [8:0] new_f = {shape_word[30:24],2'b00};
	wire [11:0] words = 12'(new_l)+12'(new_c)+12'(new_f);
	wire [13:0] budget = new_v*new_l + 14'(new_c) + 14'(new_f) +
		(new_c!=0 ? 14'd8 : 0) + (new_f!=0 ? 14'd8 : 0);
	logic bad_shape;
	always_ff @(posedge clk) bad_shape <= shape_word[15:13]!=0 || new_v[1:0]!=0 || budget>1280 ||
		(shape_word[31] ? words>512 : shape_word[30:16]!=0);
	logic [1:0] probe;

	wire ramp_port = bus_addr==12'h01c;
	wire [3:0] regno = bus_addr[5:2];
	wire bad_legacy = regno==0 ? |bus_data[31:24] : regno==1 ? |bus_data[31:12] :
		regno==7 ? |bus_data[31:1] : |bus_data[31:8];
	assign regno_ok = bus_addr[5]==0 && !bad_legacy;
	logic cmd_busy;
	always_comb begin
		case (cmd)
			STOP: cmd_busy = mode==LOADING || mode==PRIME;
			BEGIN_LOAD,DROP: cmd_busy = mode!=STOPPED;
			COMMIT: cmd_busy = mode!=LOADING;
			RUN: cmd_busy = !installed || (mode!=STOPPED && mode!=FACTORY);
			APPLY: cmd_busy = mode!=RUNNING;
			default: cmd_busy = 0;
		endcase
	end
	always_comb begin
		refusal = 0;
		if (legacy && writing) begin
			if (regno>=8) refusal = 1;
			else if (bad_legacy) refusal = 3;
			else if (mode!=FACTORY || pending!=0) refusal = 4;
		end else if (dsp && !writing) begin
			if (command || bus_addr==12'h614 || bus_addr==12'h618) refusal = 1;
		end else if (dsp) begin
			case (bus_addr[5:2])
				1: begin
					if (bus_data==0 || bus_data>8 || (cmd==COMMIT && mode==LOADING &&
						(!have_id || cursor!=limit)) ||
						(cmd==APPLY && mode==RUNNING && staged==0)) refusal = 3;
					else if (cmd_busy || (pending!=0 && cmd!=QUIET)) refusal = 4;
				end
				4: begin
					if (bad_shape) refusal = 3;
					else if (mode!=LOADING || have_shape || pending!=0) refusal = 4;
				end
				11: begin
					if (bus_data==0) refusal = 3;
					else if (mode!=LOADING || !have_shape || have_id || pending!=0) refusal = 4;
				end
				5: begin
					if (mode==LOADING && cursor==limit) refusal = 3;
					else if (mode!=LOADING || !have_id || pending!=0) refusal = 4;
				end
				6: begin
					if (mode==RUNNING && {1'b0,bus_data[31:24]}>=extent &&
						controls==0 && effects==0) refusal = 3;
					else if (mode!=RUNNING || pending!=0) refusal = 4;
					else if (staged==32) refusal = 5;
				end
				default: refusal = 1;
			endcase
		end
	end
	always_comb begin
		q = 0;
		if (legacy && mode==FACTORY) q = factory_q;
		if (ramp_port && probe==2) q = 32'h44531000;
		if (dsp) case (bus_addr[5:2])
			0: q = 32'h44535002;
			2: q = {serial,10'b0,pending==APPLY,pending!=0,installed,mode};
			3: q = installed ? generation : 0;
			4: q = have_shape ? shape : 0;
			7: q = {10'b0,staged,2'b0,cursor};
			8: q = {5'b0,cost,5'b0,cost};
			9: q = {10'b0,fault};
			10: q = ticks;
			11: q = have_id ? patch_id : 0;
			default: q = 0;
		endcase
	end

	always_ff @(posedge clk) begin
		if (reset) probe <= 0;
		else if (accept) begin
			if (writing && ramp_port && probe==0 && bus_data==32'h44535000) probe <= 1;
			else if (writing && ramp_port && probe==1 && bus_data==32'hba5e1000) probe <= 2;
			else probe <= 0;
		end
	end

	wire finishing = tick && pending!=0 && (!boot && (pending!=RUN ||
		prime_ticks==1 || bad_frame));
	wire immediate = post_cmd && (cmd==BEGIN_LOAD || cmd==DROP ||
		(tick && bad_frame && cmd==APPLY));
	wire discard = post_cmd && (cmd==BEGIN_LOAD || cmd==DROP) ||
		(tick && (pending==QUIET || pending==RESTORE) && !installed);

	always_ff @(posedge clk) begin
		if (reset || discard) begin
			have_shape <= 0;
			have_id <= 0;
			cursor <= 0;
			installed <= 0;
		end else if (finishing && pending==COMMIT) installed <= 1;
		else if (wr) case (bus_addr)
			12'h610: begin
				shape <= bus_data;
				have_shape <= 1;
			end
			12'h62c: begin
				patch_id <= bus_data;
				have_id <= 1;
			end
			12'h614: cursor <= cursor+1'b1;
			default: ;
		endcase
	end

	always_ff @(posedge clk) begin
		if (reset) begin
			mode <= FACTORY;
			pending <= 0;
			serial <= 0;
			fault <= 0;
			generation <= 0;
			cost <= 0;
			ticks <= 0;
			prime_ticks <= 0;
		end else begin
			if (tick) begin
				ticks <= ticks+1'b1;
				if (bad_frame) begin
					mode <= FAILED;
					fault <= observed;
				end else if (mode==RUNNING && !silence) cost <= issues;
				if (boot) begin
					mode <= PRIME;
					prime_ticks <= effects==0 ? 1 : 24;
				end else if (mode==PRIME) prime_ticks <= prime_ticks-1'b1;
			end
			if (immediate || finishing) serial <= serial+1'b1;
			if (finishing) begin
				pending <= 0;
				case (pending)
					STOP,QUIET: mode <= STOPPED;
					RESTORE: mode <= FACTORY;
					COMMIT: begin
						mode <= STOPPED;
						fault <= 0;
						generation <= &generation ? 1 : generation+1'b1;
					end
					RUN: if (!bad_frame) begin
						mode <= RUNNING;
						cost <= 0;
						fault <= 0;
					end
					default: ;
				endcase
			end
			if (post_cmd && !immediate) pending <= cmd;
			if (post_cmd && cmd==BEGIN_LOAD) mode <= LOADING;
		end
	end

	// The receiver owns the previous page until slot 79. An APPLY transfers
	// ownership at the tick, without stretching an MMIO access.
	wire [5:0] slot = age[6:1]-6'd8;
	(* ramstyle="MLAB" *) logic [31:0] batch [0:63];
	always_ff @(posedge clk) begin
		if (param_wr) batch[{page,staged[4:0]}] <= bus_data;
		edit_q <= batch[{~page,slot[4:0]}];
		if (reset) begin
			page <= 0;
			staged <= 0;
			edits <= 0;
		end else begin
			if (param_wr) staged <= staged+1'b1;
			if (tick) begin
				edits <= pending==APPLY && !bad_frame ? staged : 0;
				if (pending==APPLY) page <= ~page;
				if (pending!=0 || bad_frame) staged <= 0;
			end
		end
	end
