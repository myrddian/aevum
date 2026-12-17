// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Reference model uses independent physical words, with no packed state RAM.
module dcache_test #(parameter integer RAM_BITS=24);
	bit clk, reset=1, fill, write_local, clean, invalidate, invalidate_line;
	bit [31:0] lookup_addr, write_addr, write_data;
	wire hit, dirty, any_dirty;
	wire [31:0] data;
	wire [RAM_BITS-12:0] victim_tag;
	wire [3:0] probe_mask;
	wire [127:0] probe_data;
	cons32_dcache #(.RAM_BITS(RAM_BITS)) dut(.*);
	always #5 clk=!clk;

	bit [511:0] valid, modified;
	bit [31:0] address[512], value[512];
	int index;
	task automatic check_output;
		assert(any_dirty==(|modified));
		assert(dirty==modified[index]);
		assert(hit==(valid[index] && address[index]==lookup_addr));
		if (valid[index]) begin
			assert(data==value[index]);
			assert(victim_tag==address[index][RAM_BITS-1:11]);
		end
		for (int i=0;i<4;i++) begin
			int word_index;
			word_index=(index & ~3)+i;
			assert(probe_mask[i]==(modified[word_index] &&
				address[word_index][31:4]==lookup_addr[31:4]));
			if (probe_mask[i]) assert(probe_data[32*i+:32]==value[word_index]);
		end
	endtask
	task automatic commit;
		if (reset) begin
			valid=0;
			modified=0;
		end else if (invalidate) begin
			for (int i=0;i<4;i++) begin
				int word_index;
				word_index=(index & ~3)+i;
				if ((invalidate_line || word_index==index) &&
					address[word_index][31:4]==lookup_addr[31:4]) begin
					modified[word_index]=0;
					valid[word_index]=0;
				end
			end
		end else if (clean) modified[index]=0;
		else if (fill || write_local) begin
			valid[index]=1;
			modified[index]=write_local;
			value[index]=write_data;
			address[index]=write_addr;
		end
	endtask
	initial begin
		@(posedge clk);
		#1;
		for (int t=0;t<50000;t++) begin
			// First dirty every row, then clean every lane, then mix
			// conflicts, probes, resets, scalar and DMA invalidations.
			int op;
			op=t<512 ? 1 : t<1024 ? 2 : $urandom_range(0,7);
			reset=t%4093==4092;
			index=t<1024 ? t%512 : $urandom_range(0,511);
			lookup_addr=($urandom_range(0,7)<<(RAM_BITS-3)) | (index<<2);
			if (valid[index] && $urandom_range(0,1)) lookup_addr=address[index];
			fill=op==0;
			write_local=op==1 || op==5;
			clean=op==2;
			invalidate=op==3 || op==4;
			invalidate_line=op==4;
			write_addr=op==5 ? lookup_addr^2048 : lookup_addr;
			write_data=$urandom;
			@(negedge clk);
			#1;
			check_output();
			@(posedge clk);
			#1;
			commit();
			assert(any_dirty==(|modified));
		end
		$display("PASS 50000 write-back operations and probe masks RAM_BITS=%d",RAM_BITS);
		$finish;
	end
endmodule
