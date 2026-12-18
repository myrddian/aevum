// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
	logic [31:0] previous_addr;
	always @(negedge clk) begin
		if (!reset && bus_command==0) assert(bus_addr==previous_addr && bus_lanes==0);
		previous_addr=bus_addr;
	end

	task automatic missing_opcode;
		begin_case();
		word(16'h0701);
		program_addr=1;
		program_data=4096;
		dispatch_we=1;
		@(negedge clk);
		dispatch_we=0;
		execute(1);
		assert(cpu.fault==4 && cpu.native_count==0 && cpu.live==0);
		reset=1;
		$display("PASS native missing opcode before issue");
	endtask

	// Index zero is unset. The first lookup must wait for M0 + 0x20
	// before sampling the entry, including its missing-target flag.
	task automatic indexed_dispatch;
		load("dispatch.uco");
		for (int missing=0;missing<2;missing++) begin
			begin_case();
			if (missing) begin
				program_addr=12'h21;
				program_data=4096;
				dispatch_we=1;
				@(negedge clk);
				dispatch_we=0;
			end
			reset=0;
			repeat(20) begin
				@(negedge clk);
				if (cpu.table_wait) begin
					freeze=1;
					repeat(2) @(negedge clk);
					assert(cpu.pc==1 && cpu.table_wait);
					freeze=0;
				end
			end
			if (missing) begin
				assert(phase==4 && cpu.fault==4 && cpu.pc==1);
			end else begin
				assert(phase==3 && cpu.last_dispatch=='h21 && cpu.a_valid[2] && cpu.a_regs[2]==1)
					else $fatal(1,"DISPATCH PC %x phase %d fault %d",cpu.pc,phase,cpu.fault);
			end
		end
		// Base 1023 plus M0=1 is out of range. A missing slot zero
		// must not hide overflow or allow any wrapped target to execute.
		begin_case();
		program_addr=1;
		program_data=cpu.control_store[1];
		program_data[56:45]=1023;
		control_we=1;
		#1;
		assert(program_accepted);
		@(negedge clk);
		control_we=0;
		reset=0;
		repeat(16) @(negedge clk);
		assert(phase==4 && cpu.fault==3 && cpu.pc==1 && cpu.last_dispatch==0);
		reset=1;
		$display("PASS indexed micro-DISPATCH target, missing entry and overflow");
	endtask
