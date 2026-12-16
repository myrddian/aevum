// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Execute a TILE/OUT group with its map entry across a line boundary.
// Observe the band via the copy port. Update VRAM through the real fabric.
module managed_pp_test;
	import v2_review_pkg::*;
	bit clk, reset=1;
	always #5 clk=!clk;
	issue_fwd_t issue_fwd;
	shade_fwd_t shade_fwd;
	local_fwd_t local_fwd;
	local_rev_t local_rev;
	local_copy_fwd_t local_copy_fwd;
	local_copy_rev_t local_copy_rev;
	scrub_fwd_t scrub_fwd;
	demand_fwd_t demand_fwd;
	demand_rev_t demand_rev;
	fill_fwd_t fill_fwd;
	fill_rev_t fill_rev;
	cache_fwd_t cache_fwd;
	read_data_fwd_t read_data_fwd;
	video_fwd_t video_fwd;
	video_rev_t video_rev;
	transfer_fwd_t transfer_fwd;
	transfer_rev_t transfer_rev;
	draining_fwd_t draining_fwd;
	wire draining_rev_take, draining_rev_visible, draining_rev_fault;
	protection_fwd_t protection_fwd;
	protection_rev_t protection_rev;
	backend_fwd_t backend_fwd;
	backend_rev_t backend_rev;
	vr_pp pp (.*);
	vr_scratch scratch (.*);
	vr_fabric fabric (.*);

	// 0x01ff contains the tile number, 0x0200 its palette bank.
	// Tile 1 begins at 0x1020, low nibble first.
	int reads, writes, vectors;
	logic [63:0] texels;
	logic [20:0] beat;
	int remaining;
	assign protection_rev.allow=1;
	always @(posedge clk) begin
		if (demand_fwd.valid && demand_rev.ready) vectors++;
		backend_rev.written<=0;
		backend_rev.beat<=remaining!=0;
		backend_rev.ready<=remaining==0;
		if (backend_fwd.send && backend_rev.ready) begin
			if (backend_fwd.write) begin
				assert(backend_fwd.base=='h204 && backend_fwd.mask==3);
				texels[15:0]<=backend_fwd.data[15:0];
				writes++;
				backend_rev.written<=1;
			end else begin
				beat<=backend_fwd.base;
				remaining<=16;
				reads++;
			end
		end else if (remaining) begin
			remaining<=remaining-1;
			beat<=beat+1'b1;
			case (beat)
				'h3f: backend_rev.data<=64'h0100000000000000;
				'h40: backend_rev.data<=64'ha0;
				'h204: backend_rev.data<=texels;
				default: backend_rev.data<=0;
			endcase
		end
	end

	task automatic issue(input logic [1:0] op, input logic [41:0] payload);
		issue_fwd={1'b1,op,payload};
		do @(posedge clk); while (!shade_fwd.ready);
		@(negedge clk);
		issue_fwd='0;
		if (op!=0) begin
			while (!shade_fwd.done) @(negedge clk);
			assert(!shade_fwd.fault);
		end
	endtask

	task automatic config_word(input logic [8:0] index, input logic [31:0] value);
		issue(0,{1'b0,index,value});
	endtask

	task automatic check_word(input logic [13:0] word_index, input logic [31:0] expected);
		local_copy_fwd={1'b1,2'd2,word_index,4'd0,32'd0};
		do @(posedge clk); while (!local_copy_rev.ready);
		@(negedge clk);
		local_copy_fwd='0;
		while (!local_copy_rev.done) @(negedge clk);
		assert(!local_copy_rev.fault && local_copy_rev.data==expected)
			else $fatal(1,"expected %h got %h",expected,local_copy_rev.data);
		@(negedge clk);
	endtask

	task automatic draw(input logic [31:0] expected, input int misses);
		int start, requests;
		start=reads;
		requests=vectors;
		issue(1,{20'd0,4'hf,18'd0});
		assert(reads-start==misses && vectors-requests==3);
		check_word(0,expected);
	endtask

	// Queue the next group while the previous tile read still owns execution.
	task automatic tile_pair;
		int requests;
		requests=vectors;
		for (int i=0;i<2;i++) begin
			issue_fwd={1'b1,2'd1,20'd0,4'hf,14'(i+1),4'd0};
			do begin
				@(posedge clk);
				assert(!shade_fwd.done);
			end while (!shade_fwd.ready);
			@(negedge clk);
		end
		issue_fwd='0;
		repeat (2) begin
			do @(negedge clk); while (!shade_fwd.done);
			assert(!shade_fwd.fault);
		end
		assert(vectors-requests==6);
		check_word(1,'ha8a7a6a5);
		check_word(2,'ha8a7a6a5);

		// An empty map cannot receive a reply. It must release the next group.
		requests=vectors;
		issue(1,{20'd0,4'h0,18'd0});
		assert(vectors==requests);
		draw('ha8a7a6a5,0);
	endtask

	initial begin
		issue_fwd='0;
		video_fwd='0;
		transfer_fwd='0;
		draining_fwd='0;
		local_copy_fwd='0;
		texels=64'h4321;
		repeat(3) @(negedge clk);
		reset=0;
		wait(scrub_fwd.initialized);
		@(negedge clk);
		config_word(16,0);
		config_word(17,0);
		config_word(32,32'h20020000); // TILE texture 0, map 1
		config_word(33,23<<26); // OUT R0
		config_word(64,'h1000);
		config_word(65,'h10080);
		config_word(66,64);
		config_word(67,'h202);
		config_word(68,'h1ff);
		config_word(69,'h10002);
		config_word(70,2);
		config_word(71,'h203);
		draw('ha4a3a2a1,3);
		draw('ha4a3a2a1,0);
		transfer_fwd={1'b1,21'h204,8'h03,64'h8765};
		do @(posedge clk); while (!transfer_rev.take);
		@(negedge clk);
		transfer_fwd='0;
		wait(transfer_rev.last);
		@(negedge clk);
		draw('ha8a7a6a5,1);
		assert(writes==1);
		issue(2,42'h10001fe);
		assert(shade_fwd.data=='h00a00100 && reads==4);
		@(negedge clk);
		tile_pair();
		$display("PASS managed TILE overlap, empty map, straddle, four-lane OUT, write invalidation and cross-line row");
		$finish;
	end
	initial #200000 $fatal(1,"managed PP timeout");
endmodule
