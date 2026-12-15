// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Only observe production buses. Consecutive grants must sustain an
// uninterrupted stream of distinct addresses, values and byte enables.
module pp_vector_test;
	import v2_review_pkg::*;
	bit clk, reset=1;
	always #5 clk=!clk;
	issue_fwd_t issue_fwd;
	shade_fwd_t shade_fwd;
	local_fwd_t local_fwd, previous;
	local_rev_t local_rev;
	demand_fwd_t demand_fwd;
	demand_rev_t demand_rev;
	vr_pp pp (.*);
	int cycles, issued, retired, writes, pending, last_write, last_done;
	int mode, next_index, bubbles;
	bit stalled, blocked, inject, fault_seen;
	wire returning = pending == 1;
	wire fault = returning && inject;
	assign local_rev = {pending<=1 && !fault && !blocked && (!stalled || cycles%7!=3),
		returning,fault,64'd0};

	function automatic logic [3:0] coverage(input int i);
		return mode==2 ? 4'((i%15)+1) : 4'hf;
	endfunction
	function automatic logic [3:0] expected_mask(input int i);
		if(mode!=2 || i%160<79) return coverage(i);
		return i%160==79 ? coverage(i)&4'h7 : 0;
	endfunction
	function automatic logic [7:0] pixel(input int i, lane);
		int x,y;
		x=(i%160)*4+lane;
		y=i/160;
		case(mode)
			0: return 0;
			1: return x;
			2: return ((x+y)*5)^x;
			3: return y;
			default: return x+17;
		endcase
	endfunction
	task automatic check_write;
		// The independent mask model skips groups whose predicate is all false.
		while(next_index<issued && expected_mask(next_index)==0) next_index++;
		assert(next_index<issued);
		assert(local_fwd.op==3 && local_fwd.mask==expected_mask(next_index));
		assert(local_fwd.payload[17:0]==next_index%16384);
		for(int j=0;j<4;j++)
			if(local_fwd.mask[j])
				assert(local_fwd.payload[32+j*8+:8]==pixel(next_index,j))
					else $fatal(1,"mode %d group %d lane %d",mode,next_index,j);
		if(!stalled && !blocked && writes) assert(cycles==last_write+1);
		last_write=cycles;
		next_index++;
		writes++;
	endtask
	always @(posedge clk) begin
		cycles++;
		if(reset) begin
			issued=0;
			retired=0;
			writes=0;
			next_index=0;
			bubbles=0;
			pending<=0;
			fault_seen=0;
			previous='0;
		end else begin
			assert(!demand_fwd.valid);
			if(previous.valid && !fault_seen) assert(local_fwd==previous);
			previous=local_fwd;
			previous.valid=local_fwd.valid && !local_rev.ready && !fault;
			if(pending) pending<=pending-1;
			if(local_fwd.valid && local_rev.ready) begin
				check_write();
				pending<=stalled ? 1+cycles%4 : 1;
			end
			if(shade_fwd.done) begin
				assert(!fault_seen && retired<issued && shade_fwd.fault==inject);
				if(!stalled && retired) assert(cycles==last_done+1);
				last_done=cycles;
				retired++;
				fault_seen=shade_fwd.fault;
			end
			if(issue_fwd.valid && issue_fwd.op==1) begin
				if(shade_fwd.ready) issued++;
				else bubbles++;
			end
		end
	end
	task automatic cfg(input int address, word);
		issue_fwd={1'b1,2'd0,1'b0,9'(address),32'(word)};
		do @(posedge clk); while(!shade_fwd.ready);
		@(negedge clk);
		issue_fwd='0;
	endtask
	task automatic pair(input int pc, word);
		cfg(32+2*pc,0);
		cfg(33+2*pc,word);
	endtask
	task automatic setup(input int which);
		reset=1;
		issue_fwd='0;
		stalled=0;
		blocked=0;
		inject=0;
		mode=which;
		repeat(3) @(negedge clk);
		reset=0;
		cfg(5,17);
		pair(0,21<<26); // LDX R0
		pair(1,(22<<26)|(1<<23)); // LDY R1
		pair(2,(1<<26)|(2<<23)|(1<<16)); // ADD R2,R0,R1
		pair(3,(9<<26)|(2<<23)|(2<<20)|(1<<19)|5);
		pair(4,(14<<26)|(1<<19)|319); // predicate X < 319
		pair(5,(5<<26)|(3<<23)|(2<<20)); // XOR R3,R2,R0
		pair(6,(23<<26)|(3<<20));
		case(mode)
			0: pair(0,23<<26);
			1: begin
				pair(0,21<<26);
				pair(1,23<<26);
			end
			3: begin
				pair(1,(21<<26)|(1<<23));
				pair(2,(23<<26)|(1<<20));
				pair(1,(22<<26)|(1<<23)); // overwrite prior producer
			end
			4: begin
				pair(1,(20<<26)|(1<<23)|(1<<19)|5);
				pair(3,(23<<26)|(2<<20));
			end
			default: ;
		endcase
	endtask
	task automatic offer(input int i, pc);
		issue_fwd={1'b1,2'd1,8'(i%160),12'(i/160),coverage(i),14'(i),4'(pc)};
	endtask
	task automatic stream(input int which, pc, count);
		setup(which);
		stalled=which>=2;
		for(int i=0;i<count;i++) begin
			offer(i,pc);
			do @(posedge clk); while(!shade_fwd.ready);
			@(negedge clk);
		end
		issue_fwd='0;
		wait(retired==count);
		repeat(3) @(negedge clk);
		while(next_index<count && expected_mask(next_index)==0) next_index++;
		assert(next_index==count && issued==count && !fault_seen);
		assert(stalled ? bubbles>0 : (bubbles==0 && writes==count));
		$display("PASS arithmetic stream %d issued %d writes %d stalls %d",which,issued,writes,bubbles);
	endtask
	task automatic flush(input bit fail);
		setup(1);
		stalled=1;
		blocked=1;
		repeat(15) begin
			offer(issued,1);
			@(negedge clk);
		end
		assert(issued>=5 && !writes && !retired);
		issue_fwd='0;
		if(fail) begin
			inject=1;
			blocked=0;
			repeat(16) @(negedge clk);
			assert(writes==1 && retired==1 && fault_seen && !shade_fwd.ready);
		end
		reset=1;
		@(negedge clk);
		reset=0;
		repeat(8) @(negedge clk);
		assert(!local_fwd.valid && !retired && !writes);
	endtask
	initial begin
		demand_rev='0;
		stream(0,0,76800);
		stream(1,1,76800);
		stream(2,6,4096);
		stream(3,2,1024);
		stream(4,3,1024);
		flush(0);
		flush(1);
		$display("PASS vector full-pipeline reset and terminal write fault");
		$finish;
	end
	initial #5000000 $fatal(1,"vector timeout");
endmodule
