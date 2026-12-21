// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// The three PLL outputs share every fourth memory edge.
module endpoint_test;
	bit clk, dsp_clk, clk_mem, reset = 1, request, write;
	initial begin #4 clk = 1; forever #16 clk = !clk; end
	initial begin #4 dsp_clk = 1; forever #8 dsp_clk = !dsp_clk; end
	always #4 clk_mem = !clk_mem;
	logic [11:0] offset;
	logic [31:0] data;
	wire ready, error, irq, aux_valid, aux_write;
	wire [2:0] refusal;
	wire [19:0] aux_word;
	wire [31:0] rdata, aux_data;
	wire signed [15:0] left, right;
	logic aux_reply;
	always_ff @(posedge clk_mem) aux_reply <= aux_valid;
	cons32_audio_endpoint dut (.*, .aux_accept(aux_valid), .aux_q(32'h08000800));

	// Sample between DSP edges, away from the coincident PLL transitions.
	// A single CPU tick must qualify exactly one rising DSP edge.
	always @(negedge dsp_clk) if (!reset && !dut.dsp_reset)
		assert(dut.boundary == !clk) else $fatal(1,"DSP completion edge out of phase");

	int frame_clocks;
	always @(posedge clk) begin
		if (reset) frame_clocks <= 0;
		else if (dut.tick) begin
			assert(frame_clocks==724 || frame_clocks==725) else $fatal(1,"audio tick interval");
			frame_clocks <= 0;
		end else frame_clocks <= frame_clocks+1;
	end

	task automatic transfer(input bit writing, input logic [11:0] addr,
		input logic [31:0] value, input logic [2:0] reject = 0);
		int clocks;
		request = 1;
		write = writing;
		offset = addr;
		data = writing ? value : 0;
		clocks = 0;
		do begin
			@(posedge clk);
			clocks++;
			if (clocks > 12) $fatal(1, "stalled %h", addr);
		end while (!ready);
		assert(!error && refusal == reject) else $fatal(1,"refusal %d for %h",refusal,addr);
		if (addr == 'h628) assert(clocks == 4);
		if (addr >= 'h400 || addr == 'h01c) assert(clocks == 3 || clocks == 4);
		if (!writing && reject==0) assert(rdata == value)
			else $fatal(1,"read %h got %h expected %h",addr,rdata,value);
		#1 request = 0;
	endtask

	task automatic frame;
		do @(posedge clk); while (!dut.tick);
		#1;
	endtask

	task automatic probe;
		transfer(1,'h01c,'h44535000);
		transfer(1,'h01c,'hba5e1000);
		transfer(0,'h008,'hffff);
		transfer(0,'h01c,0);
		transfer(1,'h01c,'h44535000);
		transfer(1,'h01c,'hba5e1000);
		transfer(0,'h01c,'h44531000);
		transfer(0,'h01c,0);
		transfer(0,'h600,'h44535002);
		transfer(1,'h600,0,1);
		transfer(0,'h604,0,1);
		transfer(1,'h400,'h123456);
		transfer(0,'h400,'h123456);
	endtask

	task automatic sample_limits;
		transfer(1,'h000,'h400000,3);
		transfer(1,'h000,'h3ffffc);
		transfer(1,'h004,'h12345678);
		transfer(0,'h000,0);
		transfer(1,'h100,'h400000,3);
		transfer(1,'h100,'h3ffff8);
		transfer(1,'h104,'h3fffff);
		transfer(1,'h108,'h3fffff);
		transfer(1,'h110,65536);
		transfer(1,'h11c,67,3); // Outside the 16-bit sample range.
		transfer(1,'h11c,65);
		frame();
		repeat (64) @(posedge clk);
		#1;
		transfer(0,'h108,'h3ffff8); // Wrap the last byte to START.
		transfer(1,'h11c,0);
		transfer(1,'h100,'h1ffff8);
		transfer(1,'h104,'h1fffff);
		transfer(1,'h108,'h1fffff);
		transfer(1,'h11c,67);
		transfer(1,'h130,'h1ffff8);
		transfer(1,'h134,'h200000);
		transfer(1,'h138,'h1ffff8);
		transfer(1,'h13c,2,3);
		transfer(1,'h134,'h1fffff);
		transfer(1,'h13c,2);
		frame();
		repeat (64) @(posedge clk);
		#1;
		transfer(0,'h108,'h1ffff8);
		transfer(0,'h13c,0);
		$display("PASS PCM 4 MiB cursor, last byte loop and last halfword replacement");
	endtask

	task automatic pcm;
		for (int i=0; i<12; i++) begin
			transfer(1,12'('h104+i*64),7);
			transfer(1,12'('h110+i*64),65536);
			transfer(1,12'('h114+i*64),128);
			transfer(1,12'('h11c+i*64),67);
		end
	endtask

	task automatic play(input int fd);
		int words, frames, l, r;
		logic [31:0] patch, shape, payload;
		assert($fscanf(fd,"%x %x %d %d",patch,shape,words,frames)==4);
		transfer(1,'h604,1);
		frame();
		transfer(1,'h604,2);
		transfer(1,'h610,0,3);
		transfer(1,'h610,shape);
		transfer(1,'h62c,patch);
		for (int i=0; i<words; i++) begin
			assert($fscanf(fd,"%x",payload)==1);
			transfer(1,'h614,payload);
		end
		transfer(0,'h61c,words);
		transfer(1,'h614,0,3);
		transfer(1,'h604,3);
		frame();
		transfer(0,'h60c,1);
		pcm();
		frame();
		frame();
		transfer(1,'h604,4);
		transfer(1,'h400,0,4);
		for (int i=0; i<frames; i++) begin
			if (i==60) begin
				transfer(1,'h618,'h01001000);
				transfer(1,'h604,5);
			end
			frame();
			assert($fscanf(fd,"%d %d",l,r)==2);
			if (32'(left)!=l || 32'(right)!=r)
				$fatal(1,"frame %d got %d %d expected %d %d",i,left,right,l,r);
		end
		transfer(0,'h624,0);
		transfer(1,'h604,6);
		frame();
		frame();
		assert(left!=0 && right==0);
		transfer(1,'h604,7);
		frame();
		transfer(0,'h60c,1);
		transfer(0,'h400,0);
		$display("PASS %d words, %d stereo ticks vs emulator with 12 PCM voices and live gain",words,frames);
	endtask

	initial begin
		int fd;
		fd = $fopen("samples.txt","r");
		assert(fd!=0);
		repeat (8) @(posedge clk);
		#1 reset = 0;
		repeat (4) @(posedge clk);
		#1;
		probe();
		play(fd);
		reset = 1;
		repeat (5) @(posedge clk);
		#1 reset = 0;
		// First tick at ceil(320000 / 441) = 726 CPU edges after reset. The
		// bus must retry the capture rather than returning stale FRAME.
		repeat (724) @(posedge clk);
		#1;
		transfer(0,'h628,1);
		transfer(0,'h60c,0);
		$display("PASS warm reset and simultaneous tick / FRAME capture");
		sample_limits();
		$fclose(fd);
		$finish;
	end
endmodule
