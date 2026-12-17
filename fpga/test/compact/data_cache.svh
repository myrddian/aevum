// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

int hits, reads, device_reads;
always @(posedge clk) begin
	if (reset) begin
		hits<=0;
		reads<=0;
		device_reads<=0;
	end else begin
		if (cpu.data_hit) begin
			assert(!cpu.retire && !cpu.start_own && !cpu.own_done);
			hits<=hits+1;
		end
		if (cpu.own_done && bus_command==1) begin
			if (bus_addr[31:24]==0) reads<=reads+1;
			else device_reads<=device_reads+1;
		end
	end
end

task automatic data_cache;
	begin_case();
	ram[256]='h11223344;
	ram[768]='h55667788;
	lit('h400); word('h0c);
	lit('h401); word('h18);         // byte hit in the same word
	lit('hc00); word('h0c);         // same index, different tag
	word('h03);
	lit('h400); word('h0c);         // refill original
	execute();
	assert(hits==1 && reads==3 && cpu.nos=='h33 && cpu.tos=='h11223344);

	begin_case();
	lit('h76543210); lit('h400); word('h0d);
	lit('h400); word('h0c);
	lit('hab); lit('h402); word('h1a);
	lit('h400); word('h0c);
	execute();
	assert(stores==2 && reads==1 && hits==1 && ram[256]=='h76ab3210);
	assert(cpu.nos=='h76543210 && cpu.tos==ram[256]);
	$display("PASS data tags, byte hits, write-through allocation and partial invalidation");

	begin_case();
	lit('h40c); word('h0c);
	lit('h40c); word('h0c);
	ram[259]=8;
	external_addr='h400;
	fork
		begin
			wait(cpu.live==1 && cpu.tos==8);
			@(negedge clk);
			freeze=1;
			external_write=1;
			ram[259]=42;
			@(negedge clk);
			external_write=0;
			@(negedge clk);
			freeze=0;
		end
		begin execute(); end
	join
	assert(hits==0 && reads==2 && cpu.nos==8 && cpu.tos==42);
	external_addr=16;
	$display("PASS DMA snoop invalidates the fourth word of a cached line");

	begin_case();
	lit('hf005d000); word('h0c);
	lit('hf005d000); word('h0c);
	execute();
	assert(device_reads==3 && hits==0 && cpu.tos=='h1000000); // boot plus two MMIO reads

	begin_case();
	lit('h400); word('h0c);
	lit('h401); word('h0c);          // misaligned LOAD cannot use the warm word
	execute(1);
	assert(hits==0 && reads==2 && cpu.fault==7 && cpu.tos=='h401);
	$display("PASS MMIO bypass and precise unaligned fault on a warm index");
endtask

// A captured return word belongs to the held microinstruction, even if
// DMA invalidates the backing line before the CPU is allowed to retire.
task automatic held_return;
	begin_case();
	word('h0110);                     // CALL to slot 2, return address 2
	word(0);
	word('h2a01);
	word('h11);
	fork
		begin
			wait(cpu.direct_return && cpu.response_valid);
			@(negedge clk);
			freeze=1;
			external_addr='hfffff0;
			external_write=1;
			ram[4095]='hbad;
			@(negedge clk);
			external_write=0;
			repeat(3) begin
				assert(cpu.response_valid && cpu.response_data==2);
				assert(!cpu.retire && !cpu.start_own && cpu.rsp=='hfffffc);
				@(negedge clk);
			end
			freeze=0;
			#1;
			assert(cpu.retire && cpu.direct_return && cpu.ordinary==0);
			assert(cpu.fetch_unit.new_npc==2 && !cpu.data_hit && !cpu.own_done);
		end
		begin execute(); end
	join
	external_addr=16;
	assert(cpu.rsp=='h1000000 && cpu.live==1 && cpu.tos==42);
	assert(hits==1 && stores==1 && ram[4095]=='hbad);
	$display("PASS held RET bypasses ALU and survives DMA invalidation without replay");
endtask

// Displace the return word, then exercise a late bus reply and a fault.
task automatic missed_return;
	for (int fault=0;fault<2;fault++) begin
		begin_case();
		word('h0110);
		word(0);
		lit('h7fc);
		word('h0c);
		word('h11);
		fail_return=fault;
		execute(fault);
		assert(hits==0 && !cpu.response_valid && stores==1);
		if (fault) begin
			assert(cpu.fault==7 && cpu.rsp=='hfffffc);
		end else begin
			assert(cpu.rsp=='h1000000 && cpu.live==1);
		end
	end
	fail_return=0;
	$display("PASS RET miss consumes one bus reply and preserves RSP on fault");
endtask
