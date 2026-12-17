// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Reuse the private CPU harness so these run with the real dispatch image.
always @(posedge clk) if (!reset && cpu.retire && cpu.ir==8'h0f)
	assert(cpu.first_native && cpu.fast_jz && cpu.native_step);

task automatic frontend;
	begin_case();
	word('h0001);
	word('h0ffe);                 // wide JZ to byte 10
	word(10);
	word(0);
	word('hff);                   // must not fault on the fall-through
	word('h2a01);
	execute();
	assert(cpu.live==1 && cpu.tos==42 && cpu.m_regs[5]==10);

	begin_case();
	word('h0efe);
	word('h800);                  // identical cache index, different tag
	word(0);
	slot=1024;
	word('h2a01);
	execute();
	assert(cpu.live==1 && cpu.tos==42);

	begin_case();
	lit('h2a01);                  // replace first word with LIT 42, HALT
	word('h0001);
	word('h0d);                    // STORE
	word('hfa0e);                  // jump back to the modified instruction
	execute();
	assert(stores==1 && cpu.live==1 && cpu.tos==42);
	$display("PASS one-step wide JZ, cache tag alias and self-modifying code");

	begin_case();
	word('h050e);
	slot=6;
	lit('h12345678);               // starts at byte 12, ends in next DMA line
	word('hfc0e);                  // loop to byte 12
	fork
		begin
			wait(cpu.ir_address==18);
			@(negedge clk);
			freeze=1;
			external_write=1;
			ram[4]='h0000abcd;       // replace upper half of literal and JMP with HALT
			@(negedge clk);
			external_write=0;
			@(negedge clk);
			freeze=0;
		end
		begin execute(); end
	join
	assert(cpu.live==2 && cpu.nos=='h12345678 && cpu.tos=='habcd5678);
	$display("PASS DMA invalidates the cached tail of a wide instruction");

	begin_case();
	lit('h12345678);
	fail_tail=1;
	execute(1);
	assert(cpu.fault==7 && cpu.live==0 && cpu.fault_address==4);
	fail_tail=0;
	$display("PASS precise fault on second instruction word");
endtask
