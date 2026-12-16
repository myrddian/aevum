// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Replay CP packets with a single outstanding transaction. Compare every
// write to the original rectangle, even when source and destination overlap.
module copy_test;
	import v2_review_pkg::*;
	bit clk, reset=1;
	always #5 clk=!clk;
	issue_fwd_t issue_fwd;
	copy_fwd_t copy_fwd;
	local_copy_fwd_t local_copy_fwd;
	local_copy_rev_t local_copy_rev;
	read_data_fwd_t read_data_fwd;
	transfer_fwd_t transfer_fwd;
	transfer_rev_t transfer_rev;
	vr_blitter dut (.*);

	bit [7:0] mem[0:1048575], expected[0:1048575];
	bit required_lane[0:1048575];
	int cycles, pending, base, outputs, reads, requests, writes, inject;
	int last_address, size, cases;
	bit backwards, writing, held, ideal;
	transfer_fwd_t hold;
	wire take=transfer_fwd.valid && !pending && (ideal || cycles%5>1);
	wire error=pending && inject>0 && requests==inject;
	wire give=pending && !writing && !error && (ideal || cycles%7!=0);
	wire last=error || (pending && writing) || (give && pending==1);
	assign transfer_rev={take,give,last,error};
	for (genvar k=0;k<8;k++)
		assign read_data_fwd.data[k*8+:8]=mem[(base+128-pending*8+k)&1048575];

	task automatic check_word;
		int lane, address;
		for(int k=0;k<8;k++) begin
			lane=backwards ? 7-k : k;
			if(transfer_fwd.be[lane]) begin
				address=transfer_fwd.beat_index*8+lane;
				assert(address<size && required_lane[address]);
				assert(backwards ? address<last_address : address>last_address);
				assert(transfer_fwd.data[lane*8+:8]==expected[address])
					else $fatal(1,"case %d byte %h",cases,address);
				mem[address]=transfer_fwd.data[lane*8+:8];
				required_lane[address]=0;
				last_address=address;
				outputs++;
			end
		end
	endtask

	always @(posedge clk) begin
		cycles<=cycles+1;
		if (reset) begin
			pending<=0;
			held<=0;
		end else begin
			assert(!local_copy_fwd.valid);
			if (held) assert(hold==transfer_fwd);
			hold<=transfer_fwd;
			held<=transfer_fwd.valid && !take;
			if (take) begin
				requests++;
				writing<=|transfer_fwd.be;
				if (|transfer_fwd.be) begin
					check_word();
					writes++;
					pending<=1;
				end else begin
					reads++;
					base<=(transfer_fwd.beat_index*8)&~127;
					pending<=16;
				end
			end else if (last) pending<=0;
			else if (give) pending<=pending-1;
		end
	end

	task automatic put(input int data);
		issue_fwd={1'b1,2'd3,10'd0,data};
		do @(posedge clk); while(!copy_fwd.ready);
		@(negedge clk);
		issue_fwd='0;
	endtask

	task automatic prepare(input int src, dst, sp, dp, w, h, input bit rev,
		input int op, mode, input bit transparent, output int count, sectors, read_dst, active);
		int addr, prev, tag, j, k, last_tag, prev_word;
		bit [7:0] pixel;
		size=w==640 && h==384 ? 1048576 : 32768;
		cases++;
		backwards=rev;
		last_address=rev ? size : -1;
		outputs=0;
		reads=0;
		requests=0;
		writes=0;
		count=0;
		sectors=0;
		prev=-1;
		last_tag=-1;
		read_dst=0;
		active=0;
		for (int i=0;i<size;i++) begin
			mem[i]=transparent ? 8'h39 : 8'(i*13+(i>>7)*43+cycles);
			expected[i]=mem[i];
			required_lane[i]=0;
		end
		for (int r=0;r<h;r++) begin
			j=rev ? h-1-r : r;
			prev_word=-1;
			for (int c=0;c<w;c++) begin
				k=rev ? w-1-c : c;
				addr=dst+j*dp+k;
				tag=(src+j*sp+k)>>7;
				if (op!=5 && tag!=prev) sectors++;
				prev=tag;
				pixel=op==5 ? 8'h39 : mem[src+j*sp+k];
				if (op!=4 || pixel!=8'h39) begin
					count++;
					if (prev_word!=(addr>>3)) active++;
					prev_word=addr>>3;
					if (mode!=0 && last_tag!=(addr>>7)) read_dst++;
					last_tag=addr>>7;
					required_lane[addr]=1;
					case (mode)
						0: expected[addr]=pixel;
						1: expected[addr]=mem[addr]^pixel;
						2: expected[addr]=mem[addr]&pixel;
						3: expected[addr]=mem[addr]|pixel;
					endcase
				end
			end
		end
	endtask

	task automatic run(input int src, dst, sp, dp, w, h, input bit rev,
		input int fail=0, op=3, mode=0, input bit transparent=0);
		int count, sectors, read_dst, active, before_cycle;
		inject=fail;
		prepare(src,dst,sp,dp,w,h,rev,op,mode,transparent,count,sectors,read_dst,active);
		before_cycle=cycles;
		put(op|(int'(rev)<<31)|(mode<<9)|(32'h39<<11));
		put(src);
		put(dst);
		put(sp);
		put(dp);
		put((w-1)|((h-1)<<12));
		if (fail<0) begin
			wait(requests>=-fail);
			@(negedge clk);
		end else begin
			wait(copy_fwd.done);
			@(negedge clk);
			assert(copy_fwd.fault==(fail!=0));
			if (fail==0) begin
				assert(outputs==count);
				if (!scalar) begin
					assert(writes==active && reads==sectors+read_dst);
					if (ideal && w==640) begin
						assert(reads==2304 && writes==30720);
						assert(cycles-before_cycle==(src==160 ? 167815 : 168583));
					end
				end
				for(int i=0;i<size;i++) assert(mem[i]==expected[i]);
				if (ideal && w==640)
					$display("rink x=%d sectors=%d writes=%d clocks=%d",src%960/2,reads,writes,cycles-before_cycle);
				if (ideal && w==17) begin
					assert(cycles-before_cycle==(transparent ? 38 : op==5 ? 44 : 66));
				end
			end
		end
		if (fail) reset=1;
		repeat(3) @(negedge clk);
		reset=0;
	endtask

	bit scalar;
	initial begin
		issue_fwd='0;
		local_copy_rev='0;
		repeat(3) @(negedge clk);
		reset=0;
		scalar=$test$plusargs("scalar");
		ideal=1;
		for(int x=80;x<84;x++) run(2*x,524288+56*640,960,640,640,384,0);
		if (scalar) $finish;
		run(0,16384,0,0,17,1,0,0,4,1,1);
		run(0,16384,0,0,17,1,0,0,5,3);
		run(0,16384,0,0,17,1,0,0,3,2);
		ideal=0;
		for (int i=0;i<16;i++) begin
			run(8*i,16384+8*i,536,560,480,21,0);
			run(8*i,16384,8,24,8,7,0);
			run(8*i,16384,4096,4096,4096,3,0);
		end
		for(int a=0;a<8;a++) for(int b=0;b<8;b++) begin
			run(120+a,16384+b,153,157,135,5,0);
			run(120+a,16384+b,153,157,135,5,1);
			run(128+a,128+b,143,143,137,5,b>a);
			run(128+a,271+b,143,143,137,5,1);
			run(271+a,128+b,143,143,137,5,0);
			run(120+a,16384+b,9,11,1+b,1,0);
			for(int m=0;m<4;m++) begin
				run(120+a,16384+b,137,141,130,4,0,0,4,m);
				run(120+a,16384+b,137,141,130,4,0,0,4,m,1);
				run(128+a,129+a,159,159,139,4,1,0,3,m);
				run(121+a,123+b,173,173,138,3,123+b>121+a,0,4,m);
				run(0,16384+b,0,135,129,4,0,0,5,m);
			end
		end
		for (int i=1;i<=18;i++) begin
			run(0,16384,480,640,480,20,0,i);
			run(0,16384,480,640,480,20,0,-i);
			run(3,16391,480,640,472,20,0,i,3,1);
			run(3,16391,480,640,472,20,0,-i,3,1);
		end
		run(0,16384,480,640,480,20,0);
		$display("PASS %d blits including overlaps, logic, key, fill, stalls, faults and reset",cases);
		$finish;
	end
	initial #1000000000 $fatal(1,"timeout");
endmodule
