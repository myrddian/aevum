// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Real CPU and adapter, synthetic CSC with one outstanding physical word.
module stream_test;
	bit clk_c, guest_reset=1, boot_hold, control_we, dispatch_we;
	always #5 clk_c=!clk_c;
	bit [11:0] program_addr;
	bit [63:0] program_data, edge_time;
	wire program_accepted;
	wire [2:0] phase;
	wire [1:0] cpu_cmd;
	wire [31:0] cpu_addr, cpu_wdata;
	wire [3:0] cpu_lanes;
	wire cpu_snoop_ready, cpu_run;
	bit cpu_probe,cpu_probe_clean,cpu_snoop_line;
	wire [3:0] cpu_probe_mask;
	wire [127:0] cpu_probe_data;
	wire [12:0] cpu_probe_tag;
	wire cpu_probe_dirty,cpu_dirty;
	bit cpu_irq, cpu_snoop_valid;
	bit [31:0] cpu_snoop_addr;
	bit [31:0] ram[0:63];
	bit [31:0] accepted;
	int left, reads, returns, chains, snoops, redirects, stale;
	bit bubbles;
	int checked, pc, advances, updates;
	bit inject, poison;
	wire cpu_done=left==1;
	wire cpu_fault=cpu_done && (accepted==256 || (poison && accepted==128));
	wire [2:0] cpu_reason=0;
	wire [95:0] cpu_extra_rdata=0;
	wire [3:0] cpu_line_mask=0;
	wire [31:0] cpu_rdata=ram[accepted[7:2]];
	wire pause_for_list=accepted==32 && snoops==0;
	wire cpu_grant=!guest_reset && !cpu_snoop_valid && !inject &&
		(left==0 || (cpu_done && !cpu_fault && !pause_for_list && !bubbles));
	wire accept=cpu_run && cpu_grant && cpu_cmd!=0;
	cons32_csc_cpu dut(.*);

	// The CPU executes 127 increments and one redirect. Poison outside
	// the program is speculative. The final pass faults on a used word.
	task automatic load(input bit table_write,input [11:0] address,input [63:0] value);
		program_addr=address;
		program_data=value;
		dispatch_we=table_write;
		control_we=!table_write;
		#1;
		assert(program_accepted);
		@(negedge clk_c);
	endtask
	localparam [63:0] REDIRECT=64'h4000000042120000;
	localparam [63:0] INC=64'h40000403c5070000;
	initial begin
		ram[63]=32'h00030000;
		repeat(2) @(negedge clk_c);
		load(0,0,REDIRECT);
		load(0,8,INC);
		load(0,9,REDIRECT);
		load(1,0,8);
		load(1,2,8);
		load(1,3,9);
		dispatch_we=0;
		guest_reset=0;
	end

	always @(posedge clk_c) if (!guest_reset) begin
		inject<=0;
		assert(dut.cpu.queued<=2);
		assert(!(cpu_done && cpu_snoop_valid));
		if (cpu_done) begin
			returns<=returns+1;
			if (!dut.own_reply) stale<=stale+1;
			if (dut.own_reply) assert(dut.cpu.bus_addr==accepted);
			if (pause_for_list) inject<=1;
		end
		if (accept) begin
			assert(cpu_cmd==1 && cpu_lanes==15 && cpu_addr[1:0]==0 && cpu_addr<=256);
			assert(left==0 || cpu_done);
			if (cpu_done) begin
				assert(cpu_addr==accepted+4 && !cpu_fault);
				chains<=chains+1;
			end
			accepted<=cpu_addr;
			reads<=reads+1;
			// Exercise cancellation during a wait, backpressure and no-credit returns.
			left<=cpu_addr==256 ? 7 : reads%43==42 ? 6 : 2;
			bubbles<=reads%17==16;
		end else if (left>0) left<=left-1;
	end

	// A list store wins arbitration after the first read at byte 32.
	// Overwrite the actual queued head before permitting further execution.
	always @(posedge clk_c) if (!guest_reset) begin
		if (inject) begin
			assert(left==0 && dut.cpu.queued!=0 && cpu_cmd==0);
			cpu_snoop_addr<={dut.cpu.npc[31:2],2'b00};
			cpu_snoop_valid<=1;
		end else if (cpu_snoop_valid && !cpu_snoop_ready) begin
			assert(!dut.cpu.admitted && dut.cpu.queued!=0);
			assert(cpu_snoop_addr[31:2]==dut.cpu.npc[31:2]);
			ram[cpu_snoop_addr[7:2]]<=32'h00020002;
		end else if (cpu_snoop_valid && cpu_snoop_ready) begin
			assert(dut.cpu.queued==0 && cpu_cmd==0);
			cpu_snoop_valid<=0;
			snoops<=snoops+1;
		end
	end

	always @(negedge clk_c) if (!guest_reset) begin
		if (dut.cpu.native_count!=checked) begin
			assert(dut.cpu.native_count==checked+1);
			assert(dut.cpu.ir_address==pc);
			assert(dut.cpu.ir==(pc[1] ? ram[pc>>2][23:16] : ram[pc>>2][7:0]));
			if (dut.cpu.ir==2) updates++;
			if (pc==254) redirects++;
			else advances++;
			pc=(pc+2)%256;
			checked++;
			if (redirects==24) poison=1;
		end
		if (phase==4) begin
			assert(dut.cpu.fault==7 && poison && pc==128);
			assert(snoops==1 && updates>=24 && stale>0 && chains>1000);
			assert(dut.cpu.a_regs[7]==advances && reads==returns);
			$display("PASS %0d chained reads, %0d redirects, %0d stale replies, DMA invalidation and poison",
				chains,redirects,stale);
			$finish;
		end
	end
	initial #200000 $fatal(1,"stream timeout at %x, accepted %x",dut.cpu.npc,accepted);
endmodule
