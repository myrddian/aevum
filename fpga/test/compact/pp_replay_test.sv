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
	logic [31:0] trace [0:768+640*480/4-1];
	bit products, stagger, title;
	logic [63:0] atlas [0:65535];
	logic [63:0] memory [0:511];
	wire [31:0] target = ddram_fwd.DDRAM_ADDR-'h6060000;
	wire [31:0] reference = products && writes>=64 ? writes+192 : writes;
	assign timebase_fwd={cycles[1:0]==3,1'b0};
	assign ddram_rev.DDRAM_BUSY=cycles%13<4;
	assign ddram_rev.DDRAM_DOUT_READY=returning!=0 && cycles%7!=1;
	genvar lane;
	generate for (lane=0;lane<8;lane++) begin : texture
		wire [31:0] raw=8*beat+lane;
		wire [31:0] i=stagger ? raw-(raw/66048)*512 : raw;
		assign ddram_rev.DDRAM_DOUT[lane*8+:8]=title ? atlas[beat[15:0]][lane*8+:8] :
			products ? memory[beat[8:0]][lane*8+:8] :
			8'(17*i+3*(i>>8)+29*(i>>16));
	end endgenerate

	always @(posedge clk) begin
		cycles<=cycles+1;
		if (ddram_fwd.DDRAM_RD) begin
			assert(!returning && !ddram_rev.DDRAM_BUSY);
			returning<=16;
			beat<=products ? target : ddram_fwd.DDRAM_ADDR-'h6080000;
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
			if (products) memory[target]<=ddram_fwd.DDRAM_DIN;
			assert(ddram_fwd.DDRAM_DIN=={trace[769+2*reference],trace[768+2*reference]})
				else $fatal(1,"beat %0d C %h%h RTL %h",writes,trace[769+2*reference],trace[768+2*reference],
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
		if (title) $readmemh("atlas.hex",atlas);
		products=$test$plusargs("products");
		stagger=$test$plusargs("stagger");
		if (products) begin
			$readmemh("replay.hex",trace,0,1791);
			for(int i=0;i<512;i++)
				memory[i]=i<64 || (i>=256 && i<288) ? 0 : {trace[769+2*i],trace[768+2*i]};
		end else $readmemh("replay.hex",trace);
		guest_fwd='0;
		scaler_rev='0;
		repeat(4) @(negedge clk);
		reset=0;
		wait(timebase_rev.gfx_ready);
		@(negedge clk);
		for(int i=0;i<768;i++)
			if (trace[i]) put(i<704 ? 'hf0260000+4*i : 'hf0264000+4*(i-704),trace[i]);
		put('hf005c304,2);
		put('hf005c30c,1);
		wait(timebase_rev.irq9);
		start_at=cycles;
		wait(dut.dispatch_rev.complete);
		assert(!dut.validation_fwd.data[31]) else $fatal(1,"error %h",dut.validation_fwd.data);
		if (products) assert(writes==96);
		if (title) assert(writes==38400 && pairs==576*112/4*($test$plusargs("solid") ? 6 : 9));
		if (!products && !title) assert(writes==38400 && pairs==76800*($test$plusargs("velvet") ? 2 : 9));
		$display("PASS cycles=%0d pairs=%0d samples=%0d fills=%0d writes=%0d idle=%0d REG=%0d blocked=%0d",
			cycles-start_at,pairs,demand,reads,writes,idle,reg_reads,blocked);
		$finish;
	end
	initial #200000000 $fatal(1,"replay timeout");
endmodule
