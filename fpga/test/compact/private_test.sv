// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Execute the assembled native image on the compact processor. The bus model
// provides deterministic waits and disjoint code, data and return stack windows.
module private_test;
	bit clk, reset=1, control_we, dispatch_we, irq;
	always #5 clk=!clk;
	bit [11:0] program_addr;
	bit [63:0] program_data;
	wire program_accepted;
	wire [1:0] bus_command;
	wire [3:0] bus_lanes;
	wire [31:0] bus_addr, bus_wdata, bus_waited;
	wire [2:0] phase;
	bit [31:0] ram[0:4095];
	wire [11:0] index={bus_addr[20],bus_addr[12:2]};
	wire bus_ready=bus_command!=0 && bus_waited==2;
	wire [31:0] bus_rdata=bus_addr=='hf005d000 ? 'h1000000 : ram[index];
	bit fail_store, freeze, external_write, fail_tail, fail_return;
	bit [31:0] external_addr=16;
	wire bus_error=(bus_command!=0 && bus_addr[1:0]!=0) || (fail_store && bus_addr=='heffff8 && bus_command==2) ||
		(fail_tail && bus_addr==4 && bus_command==1) ||
		(fail_return && bus_addr=='hfffffc && bus_command==1);
	cons32_cpu #(.CSC(1),.PIPELINE(1)) cpu (
		.clk,.reset,.edge_time(64'd0),.control_we,.dispatch_we,.program_addr,.program_data,.program_accepted,
		.bus_command,.bus_addr,.bus_wdata,.bus_lanes,.bus_waited,.bus_rdata,.bus_ready,.bus_error,
		.irq,.phase,.host_hold(freeze),.bus_refused(1'b0),.deny_own(1'b0),.deny_prefetch(1'b0),
		.bus_extra(96'd0),.bus_mask(4'd0),.probe(1'b0),.probe_clean(1'b0),.snoop_line(1'b1),.probe_mask(),.probe_data(),
		.probe_tag(),.probe_dirty(),.cache_dirty(),
		.refusal_reason(8'b0),.external_write,.external_addr,.external_length(32'd16),
		.next_busy(),.stopping(),.continue_fetch(),.next_edge(),.event_code());
	int stores, interrupts, slot;
	always @(posedge clk) if (!reset) begin
		if (bus_ready && bus_command==2 && !bus_error) begin
			assert(bus_addr<32'h1000000 && (bus_lanes==15 || $onehot(bus_lanes)) && bus_addr[1:0]==0);
			for (int lane=0;lane<4;lane++)
				if (bus_lanes[lane]) ram[index][lane*8+:8]<=bus_wdata[lane*8+:8];
			stores<=stores+1;
		end
		if (cpu.take_irq) begin
			assert(cpu.live==64 || (cpu.live==1 && cpu.tos==33));
			interrupts<=interrupts+1;
		end
	end

	task automatic load(input string path);
		byte unsigned image[34824];
		int fd;
		fd=$fopen(path,"rb");
		assert(fd!=0 && $fread(image,fd)==34824);
		$fclose(fd);
		assert(image[4]==4);
		for (int i=0;i<5120;i++) begin
			@(negedge clk);
			program_addr=i[11:0];
			control_we=i<4096;
			dispatch_we=i>=4096;
			program_data=0;
			if (control_we) begin
				for (int j=0;j<8;j++) program_data[j*8+:8]=image[8+i*8+j];
			end else begin
				for (int j=0;j<2;j++) program_data[j*8+:8]=image[32776+(i-4096)*2+j];
			end
			#1;
			assert(program_accepted) else $fatal(1,"invalid word %0d %h",i,program_data);
		end
		@(negedge clk);
		dispatch_we=0;
	endtask

	task automatic begin_case;
		reset=1;
		irq=0;
		fail_store=0;
		slot=0;
		stores=0;
		interrupts=0;
		for (int i=0;i<4096;i++) ram[i]=0;
		repeat(2) @(negedge clk);
	endtask
	task automatic word(input [15:0] instruction);
		ram[slot>>1][slot[0]*16+:16]=instruction;
		slot++;
	endtask
	task automatic lit(input [31:0] x);
		word('h1fe);
		word(x[15:0]);
		word(x[31:16]);
	endtask
	task automatic execute(input bit should_fault=0);
		reset=0;
		for (int i=0;i<20000;i++) begin
			@(negedge clk);
			if (interrupts!=0) irq=0;
			if (phase==3 || phase==4) begin
				assert(phase==(should_fault ? 4 : 3))
					else $fatal(1,"unexpected stop NPC %x uPC %x fault %0d",cpu.npc,cpu.pc,cpu.fault);
				assert(cpu.a_regs[7]=='he00000);
				return;
			end
		end
		$fatal(1,"timeout at NPC %x uPC %x",cpu.npc,cpu.pc);
	endtask

	task automatic full_irq;
		begin_case();
		lit(512);
		word('h38);                       // SETIVEC
		for (int i=1;i<=64;i++) word((i<<8)|1);
		irq=1;
		word('h35);                       // EI at full depth
		word('h3b);                       // SAVE the restored words for inspection
		word('h50);
		word(0);
		slot=256;
		word('h2a01);
		word('h03);
		word('h37);                       // IRET
		execute();
		assert(interrupts==1 && cpu.ie && cpu.live==64 && cpu.tos==64 && cpu.nos==63);
		assert(cpu.rsp=='h1000000 && cpu.dsp=='hf00000 && stores==131);
		assert(ram[2048-65]==64);
		for (int i=1;i<=64;i++) assert(ram[2048-65+i]==i);
		$display("PASS full register IRQ entry, IRET and explicit SAVE/RESTORE of all 64 words");
	endtask

	task automatic call_result;
		begin_case();
		word('h3b);                       // empty frame
		word('h50);
		word('h101);
		word('h201);
		word('h301);
		word('h2c);                       // ROT gives 2,3,1
		word('h3b);
		word('h0110);                     // CALL one short slot ahead
		word('h0f0e);                     // JMP to slot 24
		word('h2a01);
		word('h11);                       // RET
		slot=24;
		word('h50);                       // retain result
		execute();
		assert(cpu.live==4 && cpu.tos==42 && cpu.nos==1 && cpu.dsp=='hf00000);
		assert(ram[2044]==3 && ram[2045]==2 && ram[2046]==3 && ram[2047]==1);
		$display("PASS empty frame, ROT, CALL/RET and RESTORE with return value");
	endtask

	task automatic block;
		begin_case();
		lit('h400);
		lit('h12345678);
		lit(36);
		word('h40);                       // FILLW
		word('h03);
		lit('h500);
		lit('h400);
		lit(36);
		word('h3e);                       // MOVEW
		execute();
		assert(cpu.live==1 && cpu.tos==0 && stores==72);
		for (int i=0;i<36;i++) assert(ram[320+i]=='h12345678);
		$display("PASS private block operands and multi-chunk FILLW/MOVEW");
	endtask

	task automatic nested_frames;
		begin_case();
		word('h401);
		word('h3b);                       // save [4]
		word('h501);
		word('h3b);                       // save [5]
		word('h601);
		word('h50);                       // [5, 6]
		word('h05);
		word('h50);                       // [4, 11]
		execute();
		assert(cpu.live==2 && cpu.tos==11 && cpu.nos==4);
		assert(stores==4 && cpu.dsp=='hf00000);
		begin_case();
		word('h0110);                     // CALL to slot 2
		word(0);
		word('h51);                       // EI_RET without register restore
		execute();
		assert(cpu.ie && cpu.rsp=='h1000000 && cpu.dsp=='hf00000 && cpu.live==0);
		assert(stores==1 && cpu.ir_address==2);
		$display("PASS nested explicit caller frames and independent EI_RET");
	endtask

	task automatic trap_entry;
		begin_case();
		lit('h400);
		lit('h200);
		word('h3c);                       // SETTVEC
		for (int i=0;i<64;i++) word('h101);
		word('h201);                      // overflow without touching RAM
		slot=256;
		word('h7b01);                     // handler's only operand
		ram[256+13]='h800;
		ram[256+14]='ha00;
		ram[256+15]='ha00;
		ram[256+16]='hc00;
		ram[256+17]='he00;
		ram[256+18]='he00;
		execute();
		assert(ram[256]==1 && ram[257]==2 && ram[260]=='hf00000);
		assert(cpu.dsp=='ha00 && cpu.rsp=='he00 && cpu.live==1 && cpu.tos==123 && !cpu.ie);
		assert(stores==13 && ram[2047]==0);
		$display("PASS trap from full file runs on fresh context without implicit writes");
	endtask

	task automatic capacity;
		begin_case();
		for (int i=0;i<64;i++) word('h101);
		word('h3b);
		word('h201);
		word('h50);
		execute(1);
		assert(cpu.fault==8 && cpu.live==1 && cpu.tos==2);
		assert(cpu.dsp==32'hf00000-260 && stores==65);
		begin_case();
		lit('heffff8);
		word('h23a);                      // WRCTX DS_LIMIT
		word('h101);
		word('h201);
		word('h3b);                       // needs three words
		execute(1);
		assert(cpu.fault==8 && cpu.live==2 && cpu.tos==2 && cpu.nos==1);
		assert(cpu.dsp=='hf00000 && stores==0);
		$display("PASS insufficient RAM and combined depth reject before mutation");
	endtask

	task automatic bad_frames;
		begin_case();
		lit('heffffc);
		word('h3a);                       // WRCTX DSP consumes its operand
		word('h50);
		ram[2047]=65;
		execute(1);
		assert(cpu.fault==8 && cpu.live==0 && cpu.dsp=='heffffc && stores==0);
		begin_case();
		word('h101);
		word('h201);
		word('h3b);
		fail_store=1;
		execute(1);
		assert(cpu.fault==7 && cpu.live==1 && cpu.tos==1);
		assert(cpu.dsp=='hf00000 && stores==1 && ram[2047]==2);
		$display("PASS WRCTX DSP, corrupt frame rejection and faulting save without double pop");
	endtask

	int overlapping, products, divisions, corrections;
	always @(posedge clk) if(!reset) begin
		if (cpu.admitted)
			assert(cpu.fetch_unit.dispatch_opcode==cpu.fetch_unit.opcode);
		if (cpu.slow_address && !cpu.address_valid && cpu.executing) begin
			assert(!cpu.data_access && !cpu.start_own && !cpu.retire);
		end
		if (cpu.pipe_issued) begin
			if (!cpu.integrated.pipe.empty) overlapping++;
			if (cpu.integrated.pipe.divide) divisions++;
			if (cpu.integrated.pipe.product) products++;
		end
		if (cpu.fetch_unit.resolve && cpu.fetch_unit.correction) corrections++;
		assert(!(cpu.pipe_pending && (cpu.take_irq || cpu.issue || cpu.bad_slot)));
		assert(!(cpu.pipe_commit && (cpu.retire || cpu.reg_fault!=0)));
		assert(!freeze || (!cpu.pipe_issued && !cpu.pipe_commit));
		if (cpu.fetching) assert(bus_addr[31:24]==0 || bus_addr[31:17]==15'h7fff);
	end
	task automatic arithmetic;
		begin_case();
		word('h6401);
		word('h0301);
		word('h22);                       // 100 / 3
		word('h0601);
		word('h0701);
		word('h21);                       // independent 6 * 7
		word('h05);                       // 33 + 42
		lit('h600);
		word('h0d);                       // store waits for both results
		execute();
		assert(cpu.live==0 && ram[384]==75 && stores==1 && overlapping>=3);
		assert(products==1 && divisions==1);
		begin_case();
		lit('h80000000);
		word('hff01);
		word('h22);
		word('hf901);
		word('h0301);
		word('h23);
		execute();
		assert(cpu.live==2 && cpu.nos=='h80000000 && cpu.tos=='hffffffff);
		begin_case();
		lit('hffffffff);
		lit('h80000000);
		word('h24);
		lit('hfffffffe);
		word('h0501);
		word('h25);
		execute();
		assert(cpu.live==2 && cpu.nos==1 && cpu.tos==4);
		begin_case();
		lit('h80000000);
		word('h0201);
		word('h4d);
		lit('hfffe0000);
		lit('h00018000);
		word('h4e);
		execute();
		assert(cpu.live==2 && cpu.nos=='hffffffff && cpu.tos=='hfffd0000);
		$display("PASS split DIV/MOD, DIVU/MODU, concurrent MUL and ordered store, MULH and Q16");
	endtask

	task automatic precise;
		begin_case();
		word('h6401);
		word('h0301);
		word('h22);
		word('h0001);
		word('h24);                       // original zero-divisor trap
		execute(1);
		assert(cpu.live==2 && cpu.nos==33 && cpu.tos==0 && cpu.fault==8);
		begin_case();
		word('h6401);
		word('h0301);
		word('h22);
		word('hff);                       // bad slot must wait for quotient
		execute(1);
		assert(cpu.live==1 && cpu.tos==33);
		begin_case();
		word('h6401);
		word('h0301);
		word('h22);
		word('h0201);
		word('h05);
		fork
			begin
				wait(cpu.pipe_pending);
				@(negedge clk);
				freeze=1;
				repeat(24) @(negedge clk);
				freeze=0;
			end
			begin execute(); end
		join
		assert(cpu.live==1 && cpu.tos==35);
		$display("PASS deferred fault, zero divisors and held divider completion");
	endtask

	task automatic pending_irq;
		begin_case();
		lit(512);
		word('h38);                       // SETIVEC
		word('h35);                       // EI
		word('h6401);
		word('h0301);
		word('h22);
		word('h0001);
		word('h05);
		slot=256;
		word('h37);
		fork
			begin
				wait(cpu.pipe_pending);
				@(negedge clk);
				irq=1;
			end
			begin execute(); end
		join
		assert(interrupts==1 && cpu.ie && cpu.live==1 && cpu.tos==33);
		$display("PASS IRQ waits for DIV commit and IRET resumes the interrupted instruction");
	endtask

	task automatic prediction;
		begin_case();
		word('h0301);
		word('h0101);                     // loop decrements until zero
		word('h06);
		word('h02);
		word('h010f);
		word('hfb0e);
		word('h2a01);
		execute();
		assert(cpu.live==2 && cpu.nos==0 && cpu.tos==42 && corrections!=0);
		begin_case();
		word('h0efe);                     // no speculative or demand MMIO fetch
		word('h4000);
		word('hf005);
		execute(1);
		assert(cpu.fault==7);
		$display("PASS branch recovery and prohibited device fetch");
	endtask

	`include "frontend.svh"
	`include "data_cache.svh"

	`include "dispatch.svh"

	initial begin
		indexed_dispatch();
		load("private.uco");
		missing_opcode();
		load("private.uco");
		frontend();
		data_cache();
		held_return();
		missed_return();
		arithmetic();
		precise();
		pending_irq();
		prediction();
		full_irq();
		call_result();
		nested_frames();
		trap_entry();
		capacity();
		block();
		bad_frames();
		$finish;
	end
endmodule
