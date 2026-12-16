// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Test only through the graphics buses. Hold offers under stalls and
// compare every returned lane against an independent byte pattern.
module input_cache_test;
	import v2_review_pkg::*;
	bit clk, reset=1;
	always #5 clk=!clk;
	local_fwd_t local_fwd;
	local_rev_t local_rev;
	local_copy_fwd_t local_copy_fwd;
	local_copy_rev_t local_copy_rev;
	scrub_fwd_t scrub_fwd;
	demand_fwd_t demand_fwd;
	demand_rev_t demand_rev;
	fill_fwd_t fill_fwd;
	fill_rev_t fill_rev;
	read_data_fwd_t read_data_fwd;
	cache_fwd_t cache_fwd;
	vr_scratch scratch (.*);

	int bursts;
	bit changed;
	function automatic logic [7:0] sample_byte(input logic [23:0] address);
		return address[7:0] ^ address[15:8] ^ address[23:16] ^
			(changed && address[23:7]==0 ? 8'h79 : 8'hac);
	endfunction

	task automatic supply(input int error_kind);
		logic [16:0] id;
		id=fill_fwd.line_addr;
		repeat(3) begin
			@(negedge clk);
			assert(fill_fwd.valid && fill_fwd.line_addr==id && !demand_rev.done);
		end
		fill_rev.take=1;
		@(negedge clk);
		fill_rev.take=0;
		bursts++;
		for (int beat=0;beat<16;beat++) begin
			assert(!fill_fwd.valid && !demand_rev.done);
			if (beat%3==1) @(negedge clk);
			for (int lane=0;lane<8;lane++)
				read_data_fwd.data[lane*8+:8]=sample_byte({id,beat[3:0],lane[2:0]});
			fill_rev.give=1;
			fill_rev.last=beat==15 && error_kind!=3;
			if (beat==6 && error_kind==1) fill_rev.last=1;
			if (beat==6 && error_kind==2) begin
				fill_rev.give=0;
				fill_rev.fault=1;
				fill_rev.last=1;
			end
			@(negedge clk);
			fill_rev='0;
			if (beat==6 && error_kind inside {1,2}) break;
		end
	endtask

	task automatic fetch(input logic [95:0] vector_addr, input logic [3:0] mask,
		input int expected, input int error_kind=0);
		int start;
		start=bursts;
		demand_fwd={1'b1,mask,vector_addr};
		do @(posedge clk); while (!demand_rev.ready);
		@(negedge clk);
		demand_fwd='0;
		while (!demand_rev.done) begin
			if (fill_fwd.valid) supply(error_kind);
			else @(negedge clk);
		end
		assert(demand_rev.fault==(error_kind!=0));
		assert(bursts-start==expected) else
			$fatal(1,"vector %h had %d bursts, expected %d",vector_addr,bursts-start,expected);
		if (!error_kind) for (int lane=0;lane<4;lane++) begin
			assert(demand_rev.data[lane*8+:8]==
				(mask[lane] ? sample_byte(vector_addr[lane*24+:24]) : 8'd0))
				else $fatal(1,"vector %h returned %h",vector_addr,demand_rev.data);
		end
		@(negedge clk);
		assert(!demand_rev.done);
	endtask

	task automatic sector_read(input logic [23:0] base, input int expected);
		// The first two bytes collide on one physical bank.
		fetch({base+24'd127,base+24'd41,base+24'd8,base},15,expected);
	endtask

	task automatic stream;
		int issued, replies, start;
		logic [23:0] a;
		sector_read(0,0);
		sector_read(128,0);
		start=bursts;
		issued=0;
		replies=0;
		while (replies<192) begin
			a=24'((issued%64)*4);
			demand_fwd={issued<192,4'hf,a+24'd3,a+24'd2,a+24'd1,a};
			@(posedge clk);
			if (issued<192) begin
				assert(demand_rev.ready);
				issued++;
			end
			if (demand_rev.done) begin
				assert(!demand_rev.fault);
				for (int lane=0;lane<4;lane++)
					assert(demand_rev.data[lane*8+:8]==sample_byte(24'((replies%64)*4+lane)));
				replies++;
			end else assert(replies==0);
			@(negedge clk);
		end
		assert(start==bursts);
		$display("PASS 192 consecutive texture hit requests and ordered replies");
	endtask

	// Repeated same-bank conflicts followed immediately by split vectors,
	// zero masks and hits. All four resident sectors have distinct data.
	function automatic logic [23:0] address_at(input int index, lane);
		case (index%4)
			0: return 24'(8*lane);
			1: return 24'(128*lane + ((index*5+lane)%128));
			2: return 24'((index*4+lane)%512);
			default: return 24'(index%512);
		endcase
	endfunction
	task automatic mixed_stream;
		int sent, received, start;
		logic [3:0] expected;
		logic [23:0] a;
		for(int i=0;i<4;i++) sector_read(i*128,0);
		start=bursts;
		sent=0;
		received=0;
		while (received<256) begin
			demand_fwd.valid=sent<256;
			demand_fwd.mask=sent%7==0 ? 0 : sent%3==0 ? 5 : 15;
			for(int j=0;j<4;j++) demand_fwd.address[j*24+:24]=address_at(sent,j);
			@(posedge clk);
			if (demand_fwd.valid && demand_rev.ready) sent++;
			assert(!fill_fwd.valid && !demand_rev.fault);
			if (demand_rev.done) begin
				assert(received<sent);
				expected=received%7==0 ? 0 : received%3==0 ? 5 : 15;
				for(int j=0;j<4;j++) begin
					a=address_at(received,j);
					assert(demand_rev.data[j*8+:8]==(expected[j] ? sample_byte(a) : 8'd0))
						else $fatal(1,"mixed reply %d lane %d",received,j);
				end
				received++;
			end
			@(negedge clk);
		end
		assert(start==bursts);
		$display("PASS mixed cached vectors, bank conflicts, splits, masks and ordered replies");
	endtask

	task automatic capacity;
		for (int pass=0;pass<2;pass++)
			for (int i=0;i<512;i++) sector_read(i*128,1-pass);
		// Promote A. C must evict B and all of its sectors.
		sector_read(0,0);
		sector_read('h10000,1);
		sector_read('h180,0);
		sector_read('h8000,1);
		sector_read('h8080,1);
		sector_read(0,0);
		$display("PASS 64 KiB, 64 sets x 2 ways, 512 sectors, hit promotion and whole-line eviction");
	endtask

	task automatic coherence;
		// Invalidate only the written sector. Keep siblings and the other way.
		cache_fwd={1'b1,17'd0};
		changed=1;
		@(negedge clk);
		cache_fwd='0;
		sector_read(0,1);
		sector_read('h80,0);
		sector_read('h8000,0);
		fetch({24'hffffff,24'h8000,24'd128,24'd127},15,1);
		fetch({24'hffffff,24'h8000,24'd128,24'd127},5,0);
		fetch('1,0,0);
		for (int err=1;err<=3;err++) begin
			fetch({4{24'h112200+24'(err*512)}},15,1,err);
			sector_read('h112200+err*512,1);
		end
		$display("PASS sector invalidation, split vectors, disabled lanes, early/late last and fault recovery");
	endtask

	task automatic scratch_word(input logic [15:0] addr, input logic [3:0] be, input logic [31:0] word);
		local_copy_fwd={1'b1,2'b00,addr[15:2],be,word};
		do @(posedge clk); while (!local_copy_rev.ready);
		@(negedge clk);
		local_copy_fwd='0;
		while (!local_copy_rev.done) @(negedge clk);
		assert(!local_copy_rev.fault);
		if (!be) assert(local_copy_rev.data==word);
		@(negedge clk);
	endtask

	task automatic mixed;
		scratch_word(0,0,0);
		scratch_word('h8000,0,0);
		scratch_word(4,5,'h12345678);
		scratch_word(0,0,0);
		scratch_word(4,0,'h00340078);
		scratch_word(508,0,0);
		sector_read('h20000,1);
		sector_read('h20000,0);
		scratch_word('h81fc,15,'h456789ab);
		sector_read('h20000,1);
		sector_read('h20000,1);
		scratch_word(4,0,'h00340078);
		scratch_word('h81fc,0,'h456789ab);
		scratch_word('h8000,0,0);
		$display("PASS scratch zero visibility, first masked write, one reserved way and unallocated bypass");
	endtask

	task automatic arbitration;
		// A reserved scratch read must finish before the next managed
		// vector, even when the latter arrives on the bank request edge.
		local_copy_fwd={1'b1,2'd0,14'd0,4'd0,32'd0};
		do @(posedge clk); while (!local_copy_rev.ready);
		@(negedge clk);
		local_copy_fwd='0;
		demand_fwd={1'b1,4'hf,{4{24'd0}}};
		do begin
			@(posedge clk);
			assert(!demand_rev.ready);
		end while (!local_copy_rev.done);
		assert(!local_copy_rev.fault && !local_copy_rev.data);
		do @(posedge clk); while (!demand_rev.ready);
		@(negedge clk);
		demand_fwd='0;
		// VRAM visibility coincides with tag comparison. Retry the hit.
		@(negedge clk);
		cache_fwd={1'b1,17'd0};
		changed=0;
		@(negedge clk);
		cache_fwd='0;
		while (!fill_fwd.valid) begin
			assert(!demand_rev.done);
			@(negedge clk);
		end
		assert(!fill_fwd.line_addr);
		supply(0);
		while (!demand_rev.done) @(negedge clk);
		assert(!demand_rev.fault && demand_rev.data=={4{sample_byte(0)}});
		@(negedge clk);
		// Stall a miss while a sibling becomes stale. Completing the miss
		// must not restore the invalidated sibling's validity.
		demand_fwd={1'b1,4'hf,{4{24'd128}}};
		do @(posedge clk); while (!demand_rev.ready);
		@(negedge clk);
		demand_fwd='0;
		while (!fill_fwd.valid) @(negedge clk);
		cache_fwd={1'b1,17'd0};
		changed=1;
		@(negedge clk);
		cache_fwd='0;
		supply(0);
		while (!demand_rev.done) @(negedge clk);
		assert(!demand_rev.fault && demand_rev.data=={4{sample_byte(128)}});
		@(negedge clk);
		sector_read(0,1);
		sector_read(128,0);
		$display("PASS reserved scratch read, write during hit lookup and sibling invalidation under stall");
	endtask

	// A PP band write and a copy into TRAM must both commit on this edge.
	// Alternate payload bits 13 and 14, including a first masked TRAM write.
	task automatic independent_stores;
		for (int i=0;i<4;i++) begin
			// The first claim clears the remaining rows before the next offer.
			if (i==1) while (!local_copy_rev.ready) @(negedge clk);
			local_fwd={1'b1,2'd3,4'hf,32'hfeedc000+i,17'd0,i[1:0],13'(i)};
			local_copy_fwd={1'b1,2'd0,14'(i),4'h5,32'h12345678+i};
			@(posedge clk);
			assert(local_rev.ready && local_copy_rev.ready);
			@(negedge clk);
			local_fwd='0;
			local_copy_fwd='0;
			assert(local_rev.done && !local_rev.fault);
			assert(local_copy_rev.done && !local_copy_rev.fault);
			@(negedge clk);
			assert(!local_rev.done && !local_copy_rev.done);
		end
		for (int i=0;i<4;i++) begin
			scratch_word(16'(4*i),0,32'h00340078+i);
			local_copy_fwd={1'b1,1'b1,i[0],14'(i),4'd0,32'd0};
			@(posedge clk);
			assert(local_copy_rev.ready);
			@(negedge clk);
			local_copy_fwd='0;
			assert(local_copy_rev.done && !local_copy_rev.fault && local_copy_rev.data==32'hfeedc000+i);
			@(negedge clk);
		end
		$display("PASS same-cycle independent band and masked TRAM writes");
	endtask

	task automatic restart;
		reset=1;
		repeat(3) @(negedge clk);
		reset=0;
		wait(scrub_fwd.initialized);
		@(negedge clk);
	endtask

	initial begin
		local_fwd='0;
		local_copy_fwd='0;
		demand_fwd='0;
		fill_rev='0;
		cache_fwd='0;
		restart();
		capacity();
		stream();
		mixed_stream();
		coherence();
		mixed();
		restart();
		scratch_word(4,0,0);
		sector_read(0,1);
		sector_read(0,0);
		$display("PASS reset released reservations and discarded tags");
		arbitration();
		independent_stores();
		$finish;
	end
	initial #1000000 $fatal(1,"input cache timeout");
endmodule
