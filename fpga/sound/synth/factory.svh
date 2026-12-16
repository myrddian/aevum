// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// One build 51 envelope stepper and one oscillator visit eight records.
// The bus updates readback immediately. During a scan, queue write events
// so even a short gate pulse survives until the stepper is available.
	localparam [2:0] IDLE=0, ADV=1, SYNC=2, WAVE=3, ENV=4, VOL=5, PANL=6, PANR=7;
	logic [2:0] step, index;
	logic [3:0] init_index;
	wire [5:0] reg_key = {bus_addr[8:6],bus_addr[4:2]};
	(* ramstyle="MLAB, no_rw_check" *) logic [23:0] mirror [0:63];
	logic [63:0] touched;
	(* ramstyle="MLAB, no_rw_check" *) logic [29:0] events [0:63];
	logic [5:0] head, tail;
	// Prefetch the next event so an envelope edit starts from a register.
	// The queued event is consumed before a subsequent aligned tick.
	logic buffered;
	logic [29:0] update;
	wire queued = head!=tail;
	wire [2:0] addr = step==IDLE ? update[29:27] : index;
	wire [2:0] field = update[26:24];
	wire replay = step==IDLE && init_index>=8 && !tick && buffered;
	wire frame = step==ADV;
	assign factory_busy = step!=IDLE || queued || buffered;
	always_ff @(posedge clk) begin
		if (factory_wr) mirror[reg_key] <= bus_data[23:0];
		if (factory_clear) begin
			touched <= 0;
			head <= 0;
			buffered <= 0;
			tail <= 0;
		end else begin
			if (factory_wr) begin
				touched[reg_key] <= 1;
				events[tail] <= {reg_key,bus_data[23:0]};
				tail <= tail+1'b1;
			end
			if (!buffered || replay) begin
				buffered <= queued;
				if (queued) begin
					update <= events[head];
					head <= head+1'b1;
				end
			end
		end
	end

	(* ramstyle="MLAB, no_rw_check" *) logic [23:0] pitch [0:7], phase [0:7];
	(* ramstyle="MLAB, no_rw_check" *) logic [22:0] lfsr [0:7];
	(* ramstyle="MLAB, no_rw_check" *) logic [11:0] width_mem [0:7];
	(* ramstyle="MLAB, no_rw_check" *) logic [7:0] control [0:7], attack [0:7], release_rate [0:7];
	(* ramstyle="MLAB, no_rw_check" *) logic [7:0] amplitude [0:7], pan [0:7];
	(* ramstyle="MLAB, no_rw_check" *) logic [25:0] env [0:7];
	(* ramstyle="MLAB, no_rw_check" *) logic [15:0] snapshots [0:15];
	logic [7:0] route, rises, signs;
	logic epoch, published, primed;

	wire clearing = init_index<8;
	wire [2:0] wa = clearing ? init_index[2:0] : addr;
	wire [23:0] payload = clearing ? 0 : update[23:0];
	wire [7:0] ad = attack[addr];
	wire [7:0] sr = release_rate[addr];
	wire [7:0] ctl = control[addr];
	wire [7:0] next_ad = replay && field==3 ? update[7:0] : ad;
	wire [7:0] next_sr = replay && field==4 ? update[7:0] : sr;
	wire gate_change = replay && field==2 && ctl[0]!=update[0];
	wire gate = update[0];
	wire rates_write = replay && (field==3 || field==4);
	wire [25:0] envelope_row = env[addr];
	wire [7:0] level = envelope_row[7:0];
	wire [7:0] balance = pan[index];
	logic [7:0] frame_level;
	// Same edge and frame transitions as cons32_envelope.sv.
	localparam [1:0] RELEASE=0, ATTACK=1, DECAY=2, SUSTAIN=3;
	logic [1:0] stage, edge_stage, frame_stage;
	logic [15:0] count, edge_count, frame_count;
	wire [7:0] sustain = {next_sr[7:4],next_sr[7:4]};

	function automatic [10:0] rate(input logic [3:0] n);
		case (n)
			0: return 1;
			1: return 2;
			2: return 3;
			3: return 5;
			4: return 8;
			5: return 12;
			6: return 17;
			7: return 24;
			8: return 34;
			9: return 48;
			10: return 68;
			11: return 96;
			12: return 136;
			13: return 272;
			14: return 692;
			default: return 1384;
		endcase
	endfunction
	function automatic [3:0] rate_index(input logic [1:0] s, input logic [7:0] a, r);
		return s == ATTACK ? a[7:4] : s == DECAY ? a[3:0] : r[3:0];
	endfunction

	always_comb begin
		edge_stage = stage;
		edge_count = count;
		if (gate_change) begin
			edge_stage = !gate ? RELEASE : level == 255 ? DECAY : ATTACK;
			edge_count = 0;
		end else if (rates_write) begin
			if (stage == SUSTAIN && level > sustain) edge_stage = DECAY;
			if (stage == DECAY && level <= sustain) edge_stage = SUSTAIN;
			if (edge_stage != stage || rate_index(stage,ad,sr) != rate_index(stage,next_ad,next_sr))
				edge_count = 0;
		end
	end

	wire [2:0] shift = edge_stage == ATTACK ? 0 : level <= 8 ? 5 : level <= 16 ? 4 :
	                   level <= 32 ? 3 : level <= 64 ? 2 : level <= 128 ? 1 : 0;
	wire [15:0] period = 16'(rate(rate_index(edge_stage,next_ad,next_sr))) << shift;
	always_comb begin
		frame_stage = edge_stage;
		frame_count = edge_count;
		frame_level = level;
		if (frame && edge_stage != SUSTAIN && !(edge_stage == RELEASE && level == 0)) begin
			if (edge_stage == DECAY && level <= sustain) begin
				frame_stage = SUSTAIN;
				frame_count = 0;
			end else if (edge_count + 16'd1 < period) frame_count = edge_count + 16'd1;
			else begin
				frame_count = 0;
				frame_level = edge_stage == ATTACK ? level + 8'd1 : level - 8'd1;
				if (edge_stage == ATTACK && frame_level == 255) frame_stage = DECAY;
				if (edge_stage == DECAY && frame_level == sustain) frame_stage = SUSTAIN;
			end
		end
	end
	assign {stage,count} = envelope_row[25:8];

	wire [23:0] prev = phase[addr];
	wire [23:0] advance = ctl[3] ? 0 : prev+pitch[addr];
	wire [22:0] noise = lfsr[addr];
	wire [2:0] predecessor = addr-1'b1;
	wire [23:0] sync_phase = ctl[1] && rises[predecessor] ? 0 : prev;
	wire flip = prev[23] ^ (ctl[2] && signs[predecessor]);
	logic [11:0] wave;
	always_comb begin
		case (ctl[7:4])
			1: wave = prev[22:11] ^ {12{flip}};
			2: wave = prev[23:12];
			4: wave = prev[23:12]>=width_mem[addr] ? 12'hfff : 0;
			8: wave = noise[22:11];
			default: wave = 0;
		endcase
	end
	wire selected = ctl[7:4]==1 || ctl[7:4]==2 || ctl[7:4]==4 || ctl[7:4]==8;
	wire [15:0] snapshot = snapshots[{~epoch,bus_addr[8:6]}];
	always_comb begin
		factory_q = 0;
		if (regno<8 && touched[reg_key]) factory_q = {8'd0,mirror[reg_key]};
		if (regno>=8 && published)
			factory_q[7:0] = regno==8 ? snapshot[7:0] : snapshot[15:8];
	end

	always_ff @(posedge clk) begin
		if (factory_clear) init_index <= 0;
		else if (clearing) init_index <= init_index+1'b1;
		if (clearing || (replay && field==0)) pitch[wa] <= payload;
		if (clearing || (replay && field==1)) width_mem[wa] <= payload[11:0];
		if (clearing || (replay && field==2)) control[wa] <= payload[7:0];
		if (clearing || (replay && field==3)) attack[wa] <= payload[7:0];
		if (clearing || (replay && field==4)) release_rate[wa] <= payload[7:0];
		if (clearing || (replay && field==5)) amplitude[wa] <= payload[7:0];
		if (clearing || (replay && field==6)) pan[wa] <= payload[7:0];
		if (clearing || (replay && field==7)) route[wa] <= payload[0];
		if (clearing || replay || frame)
			env[wa] <= clearing ? 0 : {frame_stage,frame_count,frame_level};
		if (clearing || frame || step==SYNC)
			phase[wa] <= clearing ? 0 : frame ? advance : sync_phase;
		if (clearing || (frame && (ctl[3] || (!prev[19] && advance[19]))))
			lfsr[wa] <= clearing || ctl[3] ? 23'h7fffff : {noise[21:0],noise[22]^noise[17]};
		if (frame) rises[index] <= !prev[23] && advance[23];
		if (step==SYNC) signs[index] <= sync_phase[23];
		if (step==WAVE) snapshots[{epoch,index}] <= {wave[11:4],level};
	end

	logic signed [15:0] fx_sample, scaled;
	logic [7:0] factor;
	logic signed [21:0] fl, fr, fs;
	// One scaler for the entire 56-clock scan. Keep the wave RAM and
	// programmable multiplier off both factory accumulation paths.
	wire signed [8:0] gain = {1'b0,factor};
	wire signed [23:0] factory_product = fx_sample * gain;
	wire signed [15:0] trunc_product = factory_product[23:8];
	always_ff @(posedge clk) begin
		if (factory_clear || tick) begin
			epoch <= factory_clear ? 0 : ~epoch;
			published <= !factory_clear && primed;
			primed <= !factory_clear;
			step <= factory_clear ? IDLE : ADV;
			index <= 0;
			fl <= 0;
			fr <= 0;
			fs <= 0;
		end else case (step)
			ADV,SYNC: begin
				index <= index+1'b1;
				if (index==7) step <= step==ADV ? SYNC : WAVE;
			end
			WAVE: begin
				fx_sample <= selected ? {~wave[11],wave[10:0],4'b0} : 0;
				factor <= level;
				step <= ENV;
			end
			ENV: begin
				fx_sample <= trunc_product;
				factor <= amplitude[index];
				step <= VOL;
			end
			VOL: begin
				scaled <= trunc_product;
				fx_sample <= trunc_product;
				factor <= ~balance;
				step <= PANL;
			end
			PANL: begin
				if (!route[index]) fl <= fl+22'(trunc_product);
				factor <= balance;
				step <= PANR;
			end
			PANR: begin
				if (!route[index]) fr <= fr+22'(trunc_product);
				else fs <= fs+22'(scaled);
				step <= index==7 ? IDLE : WAVE;
				index <= index+1'b1;
			end
			default: ;
		endcase
	end
