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
	bit fail_store;
	wire bus_error=fail_store && bus_addr=='heffff8 && bus_command==2;
	cons32_cpu #(.CSC(1)) cpu (
		.clk,.reset,.control_we,.dispatch_we,.program_addr,.program_data,.program_accepted,
		.bus_command,.bus_addr,.bus_wdata,.bus_lanes,.bus_waited,.bus_rdata,.bus_ready,.bus_error,
		.irq,.phase,.host_hold(1'b0),.bus_refused(1'b0),.deny_own(1'b0),.deny_prefetch(1'b0),
		.refusal_reason(8'b0),.external_write(1'b0),.external_addr(32'b0),.external_length(32'b0),
		.next_busy(),.stopping(),.continue_fetch(),.next_edge(),.event_code());
	int stores, interrupts, slot;
	always @(posedge clk) if (!reset) begin
		if (bus_ready && bus_command==2 && !bus_error) begin
			assert(bus_addr<32'h1000000 && bus_lanes==15 && bus_addr[1:0]==0);
			ram[index]<=bus_wdata;
			stores<=stores+1;
		end
		if (cpu.take_irq) begin
			assert(cpu.live==64);
			interrupts<=interrupts+1;
		end
	end

	task automatic load;
		byte unsigned image[34824];
		int fd;
		fd=$fopen("private.uco","rb");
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

	initial begin
		load();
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
