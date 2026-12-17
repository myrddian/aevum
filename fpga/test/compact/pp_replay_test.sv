// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Identical list, descriptors and input data to pp_replay.c. Check each
// exported word and count cache demand, ALU retirements and stall clocks.
module pp_replay_test;
	import v2_review_pkg::*;
	bit clk, reset=1;
	always #5 clk=!clk;
	guest_fwd_t guest_fwd;
	guest_rev_t guest_rev;
	timebase_fwd_t timebase_fwd;
	timebase_rev_t timebase_rev;
	ddram_fwd_t ddram_fwd;
	ddram_rev_t ddram_rev;
	scaler_fwd_t scaler_fwd;
	scaler_rev_t scaler_rev;
	v2_review dut (.*);
	int cycles, returning, beat, start_at, writes, reads, pairs, demand, blocked, idle, reg_reads;
	int lanes, remaps, reg_wait, hits, misses, out_wait, overlap, score_wait, read_wait, active_cycles;
	int general_pairs, general_lanes, vector_pairs, vector_lanes;
	int sectors;
	int dependency_wait;
	bit jitter;
	logic [31:0] noise=32'h6e756d31;
	string trace_path;
	initial if ($value$plusargs("sectors=%s",trace_path)) begin
		sectors = $fopen(trace_path, "w");
		assert(sectors != 0);
	end
	`define ENGINE dut.u_pp.engine
	`define CACHE dut.u_scratch.input_store
	`define WALK dut.u_cp.cp.executor
	// Count unused sampler opportunities with a free slot for a REG
	// blocked by a coordinate producer. Count at most one per clock.
	function automatic logic waiting_on_register();
		logic [7:0] pc, successor;
		waiting_on_register = 0;
		for (int c=0; c<`ENGINE.CONTEXTS; c++) begin
			pc = `ENGINE.group_pc[c];
			successor = pc+8'd1;
			if (`ENGINE.live[c] && !`ENGINE.complete_group[c] && !`ENGINE.killed[c] &&
				pc != `ENGINE.final_pc && !`ENGINE.control_at[pc] &&
				`ENGINE.tex_at[successor] && !`ENGINE.independent_at[successor] &&
				!`ENGINE.reserved[`ENGINE.look[c]])
				waiting_on_register = 1;
		end
	endfunction
	always @(posedge clk) begin
		noise <= {noise[30:0],^(noise & 32'h80200003)};
		if (`ENGINE.texture_mode && !`ENGINE.t_start &&
			(`ENGINE.front == 0 || `ENGINE.finish_coords) && waiting_on_register())
			dependency_wait <= dependency_wait+1;
		if (`ENGINE.v_run) begin
			vector_pairs <= vector_pairs+1;
			vector_lanes <= vector_lanes + $countones(`ENGINE.exec_mask);
		end
		// RETIRE is phase 4. Verilator 5.020 cannot resolve this nested enum label.
		if (`ENGINE.phase == 5'd4 || `ENGINE.direct_out) begin
			general_pairs <= general_pairs+1;
			general_lanes <= general_lanes + $countones(`ENGINE.exec_mask);
		end
		if (`ENGINE.w_valid) begin
			lanes <= lanes + $countones(`ENGINE.location[`ENGINE.w_id][3:0]);
			if (`ENGINE.w_op == 18) remaps <= remaps+1;
		end
		if (`ENGINE.texture_mode) active_cycles <= active_cycles+1;
		if (`ENGINE.t_read && `ENGINE.r_valid) reg_wait <= reg_wait+1;
		if (`ENGINE.out_valid && !`ENGINE.out_ready) out_wait <= out_wait+1;
		if (`CACHE.examine && |`CACHE.pending) begin
			if (sectors != 0) $fdisplay(sectors,"%x",`CACHE.sector);
			if (|`CACHE.hit) hits <= hits+1;
			else misses <= misses+1;
		end
		if (`WALK.scoreboard.shading && `WALK.scoreboard.storing) overlap <= overlap+1;
		if ((`WALK.state == `WALK.GROUP && !`WALK.group_ok) ||
			(`WALK.state == `WALK.SEND && !`WALK.blit_ok)) score_wait <= score_wait+1;
		if (dut.download_fwd.valid && !dut.download_rev.ready) read_wait <= read_wait+1;
	end
	`undef ENGINE
	`undef CACHE
	`undef WALK
	localparam int DESCRIPTORS=56*16, HEADER=DESCRIPTORS+64;
	logic [31:0] trace [0:HEADER+640*480/4-1];
	bit products, stagger, title, gravity;
	logic [63:0] atlas [0:65535];
	logic [63:0] memory [0:8703];
	wire [31:0] target = ddram_fwd.DDRAM_ADDR-'h6060000;
	wire [31:0] reference = products && writes>=64 ? writes+192 : writes;
	assign timebase_fwd={cycles[1:0]==3,1'b0};
	assign ddram_rev.DDRAM_BUSY=jitter ? noise[0] : cycles%13<4;
	assign ddram_rev.DDRAM_DOUT_READY=returning!=0 && (jitter ? noise[4] : cycles%7!=1);
	genvar lane;
	generate for (lane=0;lane<8;lane++) begin : texture
		wire [31:0] raw=8*beat+lane;
		wire [31:0] i=stagger ? raw-(raw/66048)*512 : raw;
		assign ddram_rev.DDRAM_DOUT[lane*8+:8]=title ? atlas[beat[15:0]][lane*8+:8] :
			products || gravity ? memory[beat][lane*8+:8] :
			8'(17*i+3*(i>>8)+29*(i>>16));
	end endgenerate

	always @(posedge clk) begin
		cycles<=cycles+1;
		if (ddram_fwd.DDRAM_RD) begin
			assert(!returning && !ddram_rev.DDRAM_BUSY);
			returning<=16;
			beat<=products || gravity ? target : ddram_fwd.DDRAM_ADDR-'h6080000;
			if (gravity) assert(target<8704);
			if (products) assert(target<512);
			if (title) assert(ddram_fwd.DDRAM_ADDR>='h6080000 && ddram_fwd.DDRAM_ADDR<'h6090000);
			reads<=reads+1;
		end else if (ddram_rev.DDRAM_DOUT_READY) begin
			returning<=returning-1;
			beat<=beat+1;
		end
		if (dut.u_pp.engine.w_valid) pairs<=pairs+1;
		if (dut.u_pp.engine.t_read) reg_reads<=reg_reads+1;
		if (dut.u_pp.engine.texture_mode && !dut.u_pp.engine.i_start) idle<=idle+1;
		if (dut.demand_fwd.valid && dut.demand_rev.ready) demand<=demand+1;
		if (dut.demand_fwd.valid && !dut.demand_rev.ready) blocked<=blocked+1;
		if (timebase_rev.gfx_ready && ddram_fwd.DDRAM_WE) begin
			assert(target==reference && ddram_fwd.DDRAM_BE==255);
			if (products || gravity) memory[target]<=ddram_fwd.DDRAM_DIN;
			assert(ddram_fwd.DDRAM_DIN=={trace[HEADER+1+2*reference],trace[HEADER+2*reference]})
				else $fatal(1,"beat %0d C %h%h RTL %h",writes,trace[HEADER+1+2*reference],trace[HEADER+2*reference],
					ddram_fwd.DDRAM_DIN);
			writes<=writes+1;
		end
	end

	task automatic put(input int address, data);
		guest_fwd={2'd2,address,4'hf,data};
		do @(posedge clk); while(!guest_rev.ready);
		assert(!guest_rev.error);
		@(negedge clk);
		guest_fwd='0;
	endtask

	initial begin
		title=$test$plusargs("title");
		jitter=$test$plusargs("jitter");
		if (title) $readmemh("atlas.hex",atlas);
		products=$test$plusargs("products") || $test$plusargs("wide");
		stagger=$test$plusargs("stagger");
		gravity=$test$plusargs("gravity");
		if (gravity) begin
			$readmemh("replay.hex",trace,0,HEADER+17408-1);
			for(int i=0;i<8704;i++)
				memory[i]=i<224 ? 0 : {trace[HEADER+1+2*i],trace[HEADER+2*i]};
		end else if (products) begin
			$readmemh("replay.hex",trace,0,HEADER+1024-1);
			for(int i=0;i<512;i++)
				memory[i]=i<64 || (i>=256 && i<288) ? 0 : {trace[HEADER+1+2*i],trace[HEADER+2*i]};
		end else $readmemh("replay.hex",trace);
		guest_fwd='0;
		scaler_rev='0;
		repeat(4) @(negedge clk);
		reset=0;
		wait(timebase_rev.gfx_ready);
		@(negedge clk);
		for(int i=0;i<HEADER;i++)
			if (trace[i]) put(i<DESCRIPTORS ? 'hf0260000+4*i : 'hf0264000+4*(i-DESCRIPTORS),trace[i]);
		put('hf005c304,2);
		put('hf005c30c,1);
		wait(timebase_rev.irq9);
		start_at=cycles;
		wait(dut.dispatch_rev.complete);
		if (sectors != 0) $fclose(sectors);
		assert(!dut.validation_fwd.data[31]) else $fatal(1,"error %h",dut.validation_fwd.data);
		if (products) assert(writes==96);
		if ($test$plusargs("wide")) begin
			assert(pairs == 320);
			assert(general_pairs == ($test$plusargs("wide16s") || $test$plusargs("wide32") ? 320 : 256));
		end
		if (title) assert(writes==38400 && pairs==576*112/4*($test$plusargs("solid") ? 6 : 9));
		if (gravity) assert(writes==224);
		if (!products && !title && !gravity)
			assert(writes==38400 && pairs==76800*($test$plusargs("velvet") ? 2 : 9));
		$display("PASS cycles=%0d pairs=%0d samples=%0d fills=%0d writes=%0d idle=%0d REG=%0d blocked=%0d",
			cycles-start_at,pairs+general_pairs+vector_pairs,demand,reads,writes,idle,reg_reads,blocked);
		$display("scheduled=%0d general=%0d vector=%0d",pairs,general_pairs,vector_pairs);
		$display("dependency_wait=%0d",dependency_wait);
		$display("active=%0d lanes=%0d remaps=%0d reg_wait=%0d hits=%0d misses=%0d refill_bytes=%0d",
			active_cycles,lanes+general_lanes+vector_lanes,remaps,reg_wait,hits,misses,128*reads);
		$display("output_wait=%0d scoreboard=%0d overlap=%0d read_wait=%0d",
			out_wait,score_wait,overlap,read_wait);
		$finish;
	end
	initial #200000000 $fatal(1,"replay timeout");
endmodule
