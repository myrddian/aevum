// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

	// Drive only public CPU and MEM ports. Cache the destination's old
	// contents, then spend a CPU credit during the source read.
	task automatic respond(input [31:0] where_, input [127:0] data, input bit fault=0);
		while (!mem_req) tick();
		assert(mem_burst && !mem_write && mem_addr==where_);
		{mem_extra_rdata,mem_rdata}=data;
		mem_fault=fault;
		mem_done=1;
		tick();
		mem_done=0;
		mem_fault=0;
	endtask
	task automatic program_list(input [31:0] length, input [31:0] dest,input bit warm_dest=1);
		guest_reset=1;
		tick();
		guest_reset=0;
		while(!sup_start_ready) tick();
		if (warm_dest) begin
			issue(1,'h2000,15);
			respond('h2000,128'hdeadbeef);
			check_reply(0,0,'hdeadbeef);
		end
		issue(2,'hf005e100,15,'h300); check_reply(0,0,0);
		issue(2,'hf005e104,15,2); check_reply(0,0,0);
		issue(2,'hf005e108,15,'h400); check_reply(0,0,0);
		issue(2,'hf005e10c,15,1); check_reply(0,0,0);
		issue(2,'hf005e124,15,1); check_reply(0,0,0);
		respond('h300,128'h30000000);
		respond('h400,{32'd0,length,dest,32'h1000});
		while (!mem_req) tick();
		assert(mem_addr=='h1000 && !mem_write && mem_burst && cpu_grant==(dest[31:RAM_BITS]==0));
	endtask
	localparam [127:0] line_data=128'h00000044_00000033_00000022_00000011;
	task automatic post_line(input bit fault=0);
		repeat (6) begin
			assert(mem_req && mem_burst && mem_write && mem_addr=='h2000 && mem_lanes==15);
			assert({mem_extra_wdata,mem_wdata}==line_data);
			assert(!cpu_snoop_valid && !cpu_grant && !cpu_done && !sup_quiesced);
			tick();
		end
		mem_fault=fault;
		mem_done=1;
		tick();
		mem_fault=0;
		mem_done=0;
		if (!fault) begin
			repeat (4) begin
				assert(cpu_snoop_valid && cpu_snoop_addr=='h2000);
				assert(!mem_req && !cpu_grant && !cpu_done && !sup_quiesced);
				tick();
			end
			cpu_snoop_ready=1;
			tick();
			cpu_snoop_ready=0;
		end
		assert(!cpu_snoop_valid);
	endtask
	task automatic line_cases;
		// A miss at lane 3 delivers the other three words on the same reply.
		issue(1,'h401c,15);
		respond('h4010,{32'd13,32'd12,32'd11,32'd10});
		assert(cpu_line_mask==15 && cpu_extra_rdata=={32'd10,32'd12,32'd11});
		check_reply(0,0,13);
		issue(1,'h4018,15);
		assert(cpu_line_mask==15 && cpu_extra_rdata=={32'd13,32'd10,32'd11});
		check_reply(0,0,12,1);
		// The second bank is now an unrelated tag. Never supply its data.
		memory(2,OTHER_BANK,15,0);
		issue(1,'h4010,15);
		assert(cpu_line_mask==4'b1101);
		check_reply(0,0,10,1);
		issue(1,OTHER_BANK,15);
		assert(cpu_line_mask==4'b0010);
		check_reply(0,0,'h12345678,1);
		issue(1,'h8010,15);
		respond('h8010,0,1);
		assert(cpu_line_mask==0);
		check_reply(1,0,0);
		$display("PASS CSC critical word, burst companions, independent bank tags and fault");
	endtask
	task automatic block_cases;
		program_list(4,'h2000);
		// Read old destination during the source wait. It must now be
		// replaced in all four banks, including the partial read below.
		issue(1,'h2000,3);
		assert(cpu_done && cpu_rdata=='hbeef && !cpu_fault && !cpu_grant);
		tick();
		respond('h1000,line_data);
		sup_quiesce=1;
		post_line();
		assert(!sup_quiesced && !cpu_grant);
		tick();
		assert(sup_quiesced && !cpu_grant);
		sup_quiesce=0;
		while (!cpu_grant) tick();
		repeat (24) tick();
		issue(1,'hf005e128,15); check_reply(0,0,9);
		issue(1,'hf005e13c,15); check_reply(0,0,4);
		for (int k=0;k<4;k++) begin
			issue(1,'h2000+4*k,k==2 ? 1 : 15);
			check_reply(0,0,line_data[32*k+:32],k!=2);
		end
		$display("PASS block old hit, stalled write, snoop, quiesce, progress and four new cache words");

		program_list(8,'h2000);
		// A STOP accepted during the read serializes after the first
		// line. Change the input immediately to check request retention.
		issue(2,'hf005e124,15,2);
		respond('h1000,line_data);
		post_line();
		tick();
		check_reply(0,0,0);
		repeat (12) begin assert(!mem_req); tick(); end
		issue(1,'hf005e128,15); check_reply(0,0,10);
		issue(1,'hf005e13c,15); check_reply(0,0,4);
		$display("PASS STOP behind one accepted line, no second read");

		for (int w=0;w<2;w++) begin
			program_list(8,'h2000);
			respond('h1000,line_data,w==0);
			if (w!=0) post_line(1);
			assert(!cpu_snoop_valid && !mem_req);
			tick();
			issue(1,'hf005e128,15); check_reply(0,0,'h30b);
			issue(1,'hf005e140,15); check_reply(0,0,w==0 ? 'h1000 : 'h2000);
			issue(1,'hf005e13c,15); check_reply(0,0,0);
			issue(1,'h2000,15); check_reply(0,0,'hdeadbeef,1);
		end
		$display("PASS read and write faults report precise endpoints without progress or cache change");

		// A CPU miss to a different word of the destination observes
		// the new line, even though its request predated the write.
		program_list(4,'h2000,0);
		issue(1,'h2008,15);
		respond('h1000,line_data);
		post_line();
		tick();
		check_reply(0,0,'h33);
		$display("PASS deferred CPU miss uses the updated destination cache line");

		// Four naturally aligned consecutive device addresses still
		// require four separate commands. Stall each device response.
		program_list(4,'hf0054000);
		respond('h1000,line_data);
		for (int k=0;k<4;k++) begin
			while (!slot2_sel) begin
				assert(!mem_req && !cpu_snoop_valid);
				tick();
			end
			assert(mmio_write && mmio_addr==k && mmio_wdata==line_data[32*k+:32]);
			repeat (3) begin tick(); assert(!slot2_sel && !mem_req && !cpu_snoop_valid); end
			slot2_status=1;
			tick();
			slot2_status=0;
		end
		repeat (24) begin tick(); assert(!slot2_sel && !cpu_snoop_valid); end
		issue(1,'hf005e128,15); check_reply(0,0,9);
		issue(1,'hf005e13c,15); check_reply(0,0,4);
		$display("PASS aligned MMIO COPY issues four ordered scalar writes");
	endtask
	task automatic download(input int channel);
		int bank, base;
		bank='hf005e100+channel*128;
		base='h1000+channel*256;
		issue(2,bank+52,15,7<<16); check_reply(0,0,0);
		issue(2,bank,15,base); check_reply(0,0,0);
		issue(2,bank+4,15,2); check_reply(0,0,0);
		issue(2,bank+8,15,base+16); check_reply(0,0,0);
		issue(2,bank+12,15,1); check_reply(0,0,0);
		issue(2,bank+36,15,1); check_reply(0,0,0);
		list_word(base,'h30000000);
		tick(); // Return the unused CPU grant before the next list request.
		list_word(base+4,'h100);
		tick();
		list_word(base+16,'hf005c38c);
		tick();
		list_word(base+20,base+64);
		tick();
		list_word(base+24,16);
		tick();
		list_word(base+28);
		for(int i=0;i<16;i++) begin
			while(!slot0_sel) tick();
			assert(!mmio_write && mmio_addr=='h20e3 && mmio_lanes==15);
			repeat(3) begin
				tick();
				assert(!slot0_sel && !mem_req);
			end
			slot0_rdata=base+i;
			slot0_status=1;
			tick();
			slot0_status=0;
			while(!mem_req) tick();
			assert(mem_write && mem_addr==base+64+4*i && mem_wdata==base+i);
			mem_done=1;
			tick();
			mem_done=0;
			assert(cpu_snoop_valid && cpu_snoop_addr==base+64+4*i);
			cpu_snoop_ready=1;
			tick();
			cpu_snoop_ready=0;
			tick();
		end
		tick();
		list_word(base+8);
		tick();
		list_word(base+12);
		issue(1,bank+40,15); check_reply(0,0,9);
		$display("PASS channel %0d fixed PP FIFO through CSC to 16 snooped RAM words",channel);
	endtask
