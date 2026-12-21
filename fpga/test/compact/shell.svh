// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
	// A real scaler pulses VBL even while its core framebuffer is disabled.
	int display_clock;
	always @(posedge gfx_clk) begin
		display_clock<=display_clock==1066666 ? 0 : display_clock+1;
	end
	assign scaler_rev.FB_VBL=display_clock>=1024000;
	assign scaler_rev.FB_LL=0;
	wire hs,vs,de;
	wire [23:0] rgb;
	bit video_clk;
	always #19.53125 video_clk=!video_clk;
	int visible, reads, cycles, rejects;
	int ram_reads, ram_hits;
	always @(posedge cpu_clk) if (machine.cpu_done && !machine.cpu_fault &&
	                            machine.csc.cmd == 1 && machine.csc.addr[31:RAM_BITS] == 0)
		ram_reads++;
	// Count both cache paths. A MEM stream hit is a separate controller event.
	always @(posedge cpu_clk) begin
		if (machine.csc.fast_ram && machine.csc.fast_hit) ram_hits++;
		else if (machine.csc.state==2 /* ROUTE */ && !machine.csc.from_list &&
			machine.csc.cmd==1 && !machine.csc.bad && machine.csc.reject==0 &&
			machine.csc.target==4 && machine.csc.hit_ram) ram_hits++;
	end

	task automatic report_reads;
		$display("RAM at guest cycle %d: CPU reads=%d cache hits=%d", cycles,ram_reads,ram_hits);
	endtask
	string banner="CONS-32 shell. Type help for the commands.";
	string answer="CONS-32 shell ";
	string input_line="ver";
	bit prompted, responded, submitted, tested;
	string result="Compact checks passed";
	string probe="run /BIN/PROBE";
	int confirmed;
	int matched, replied;
	task automatic type_char(input logic [7:0] ch);
		repeat(20000) @(negedge cpu_clk);
		input_push=1;
		event_word={8'd7,16'd0,ch};
		@(negedge cpu_clk);
		input_push=0;
	endtask
`ifndef TEST_IPC
	initial begin
		wait(prompted);
		$display("PASS shell banner");
		for(int i=0;i<input_line.len();i++) type_char(input_line[i]);
		type_char(10);
		submitted=1;
		if($test$plusargs("probe")) begin
			wait(responded);
			repeat(250000) @(negedge cpu_clk);
			for(int i=0;i<probe.len();i++) type_char(probe[i]);
			type_char(10);
		end
	end
	always @(posedge cpu_clk) if ((machine.devices.put && machine.devices.text)) begin
		for(int i=0;i<4;i+=2) if(machine.csc.be[i]) begin
			logic [7:0] ch;
			ch=machine.csc.payload[i*8+:8];
			if(!prompted) begin
				matched=ch==banner[matched] ? matched+1 : int'(ch==banner[0]);
				if(matched==banner.len()) prompted=1;
			end else if(submitted && !responded) begin
				replied=ch==answer[replied] ? replied+1 : int'(ch==answer[0]);
				if(replied==answer.len()) responded=1;
			end else if(responded && !tested) begin
				confirmed=ch==result[confirmed] ? confirmed+1 : int'(ch==result[0]);
				if(confirmed==result.len()) tested=1;
			end
		end
	end
`endif
	task automatic screen;
		for(int r=0;r<30;r++) begin
			string line;
			line="";
			for(int j=0;j<40;j++) begin
				logic [7:0] a,b;
				a=machine.devices.boot_video.even_char[r*40+j];
				b=machine.devices.boot_video.odd_char[r*40+j];
				line={line,a>=32 && a<127 ? a : 8'h20,b>=32 && b<127 ? b : 8'h20};
			end
			if(line!={80{8'h20}}) $display("%s",line);
		end
	endtask
	always @(posedge video_clk) if (de && !scaler_fwd.FB_EN && !scaler_fwd.FB_FORCE_BLANK && rgb!=0 &&
		characters>=expected.len()) visible++;
`ifdef TEST_IPC
	`include "ipc.svh"
`else
	always @(posedge cpu_clk) if (!machine.reset && !machine.parked) begin
		cycles++;
		if (cycles%1000033==0) begin
			$display("guest %d pc=%x phase=%d sectors=%d writes=%d pixels=%d",cycles,machine.soc.cpu.npc,phase,reads,
				calls,visible);
			screen();
			$display("uPC=%x cmd=%d address=%x age=%d stall=%b",machine.soc.cpu.pc,machine.csc.cmd,machine.csc.addr,
				machine.soc.waited,machine.gfx.request && !machine.cpu_done);
			$fflush();
		end
	end
`endif
	initial begin
		string disk;
		int df;
		reg [7:0] sector [0:511];
		if(!$value$plusargs("disk=%s",disk)) $fatal(1,"disk path");
		df=$fopen(disk,"rb");
		if(!df) $fatal(1,"missing disk");
		wait(initialized);
		@(negedge cpu_clk);
		mount=1; image_bytes=33554432; readonly_image=1;
		@(negedge cpu_clk);
		mount=0;
		forever begin
			@(negedge cpu_clk);
			if(sd_wr) $fatal(1,"write request to read-only image");
			if(sd_rd) begin
				if($fseek(df,sd_lba*512,0)!=0 || $fread(sector,df)!=512) $fatal(1,"short read");
				reads++;
				if(reads<=10) $display("sector request %d",sd_lba);
				repeat(9) @(negedge cpu_clk);
				ack=1; buffer_wr=1;
				for(int n=0;n<256;n++) begin
					buffer_addr=n[7:0]; buffer_data={sector[2*n+1],sector[2*n]};
					@(negedge cpu_clk);
				end
				ack=0; buffer_wr=0;
			end
		end
	end
	reg [7:0] kernel[0:524287];
	int calls, characters;
	`ifdef TEST_DISK_BOOT
	string expected="boot: loading KERNEL from target 0";
	`else
	string expected="boot: validating kernel image";
	`endif
	always @(posedge cpu_clk) if(!machine.reset) begin
`ifdef CPU_PROFILE
		// A guest that must stop the machine reports the CPU fault code instead of a result.
		if (phase==4 && $test$plusargs("expect_stop")) begin
			$display("STOP fault=%0d", machine.soc.cpu.fault);
			$finish;
		end else if (phase==3 && $test$plusargs("profile_halt")) begin
			int expected_result;
			if (!$value$plusargs("profile_halt=%d",expected_result)) $fatal(1,"missing C result");
			assert(machine.soc.cpu.live==1 && machine.soc.cpu.tos==expected_result);
			profile_report();
			if ($test$plusargs("wb_flush")) begin
				int elapsed;
				assert(machine.cpu_dirty);
				@(negedge cpu_clk);
				warm=1;
				elapsed=0;
				while (!machine.sup_quiesced && elapsed<20000) begin
					assert(!machine.guest_reset && !machine.allow_file);
					@(negedge cpu_clk);
					elapsed++;
					// A single stop pulse must persist through the dirty sweep.
					if (RAM_BITS==24) warm=0;
				end
				assert(machine.sup_quiesced && !machine.cpu_dirty && !machine.guest_reset);
				@(negedge cpu_clk);
				assert(machine.parked && machine.guest_reset && !machine.cpu_grant);
				@(negedge cpu_clk);
				assert(machine.parked && machine.guest_reset==warm);
				// Account for the final posted store at the physical pins.
				repeat (64) @(negedge cpu_clk);
				assert({chip0.memory['hc201],chip0.memory['hc200]}===32'h44556677);
				assert({chip1.memory['hc3ff],chip1.memory['hc3fe]}===32'h11223344);
				if (RAM_BITS==25) begin
					// Byte address 0x01030404 on chip 0, 0x01030fe0 on chip 1.
					assert({chip0.memory['h40c203],chip0.memory['h40c202]}===32'h77665544);
					assert({chip1.memory['h40c3f1],chip1.memory['h40c3f0]}===32'h76543210);
					$display("PASS 32 MiB high code, dirty eviction, DMA and high writes at SDRAM pins");
				end
				$display("PASS dirty handoff in %0d clocks",elapsed);
			end else $display("HALT tos=%x live=%d", machine.soc.cpu.tos,machine.soc.cpu.live);
			$finish;
		end else
`endif
		if(phase==4 || phase==3) begin
			screen();
			$fatal(1,"stopped phase=%d pc=%h",phase,machine.soc.cpu.pc);
		end
		if(machine.cpu_done && machine.csc.cmd!=0 && machine.csc.addr[31]) begin
			if(machine.cpu_reason!=0) rejects++;
			if(calls<4 || machine.cpu_fault || (machine.cpu_reason!=0 && rejects<20))
				$display("MMIO cmd=%d addr=%h write=%h read=%h lanes=%x error=%d refusal=%d",
					machine.csc.cmd,machine.csc.addr,machine.csc.payload,machine.cpu_rdata,machine.csc.be,
					machine.cpu_fault,machine.cpu_reason);
			calls++;
			if(machine.cpu_fault) $fatal(1,"peripheral rejected access");
			if(characters<expected.len() && machine.csc.cmd==2 &&
			   machine.csc.addr>=32'hf0057000 && machine.csc.addr<32'hf00570a0)
				for(int b=0;b<4;b+=2)
					if(machine.csc.be[b] && machine.csc.addr+b==32'hf0057000+2*characters &&
					   machine.csc.payload[b*8+:8]==expected[characters]) begin
						characters++;
						if(characters==expected.len()) begin
							$display("PASS real CPU wrote first line to boot console: %s",expected);
						end
					end
		end
	end
	// Drive the same halfword interface as MiSTer. Keep the address and
	// payload stable through backpressure. Observe the CPU reset interlock.
	task automatic load_native(input int length);
		native_dl=1;
		@(negedge cpu_clk);
		for (int i=0;i<length;i+=2) begin
			file_address=i[26:0];
			file_data={kernel[i+1],kernel[i]};
			while (file_wait) @(negedge cpu_clk);
			wr=1;
			@(negedge cpu_clk);
			wr=0;
			assert(machine.reset);
		end
		native_dl=0;
		@(negedge cpu_clk);
		while (machine.native_hold) begin
			assert(machine.reset);
			@(negedge cpu_clk);
		end
		$display("PASS native loader completed %0d bytes and cleared RAM through SDRAM",length);
		$fflush();
	endtask
	initial begin
		int fd,n,k;

		begin
			string micro;
			if(!$value$plusargs("micro=%s",micro)) $fatal(1,"missing microcode path");
			fd=$fopen(micro,"rb");
		end
		if(!fd || $fread(bytes,fd)!=34824) $fatal(1,"bad microcode");
		$fclose(fd);
		begin
			string native_file;
			if(!$value$plusargs("kernel=%s",native_file)) $fatal(1,"missing kernel path");
			fd=$fopen(native_file,"rb");
		end
		if(!fd) $fatal(1,"missing kernel");
		n=$fread(kernel,fd);
		$fclose(fd);
		assert(n>8 && n<524288 && n%2==0);
		repeat(3) @(posedge cpu_clk);
		@(negedge clk_mem);
		cold=0;
		wait(initialized);
		@(negedge cpu_clk);
		if ($test$plusargs("cold")) begin
			$display("PASS cold SDRAM initialization");
			$fflush();
			load_native(n);
		end else for(int i=0;i<n-8;i+=2) begin
			k=((i>>12)<<10)|((i>>1)&1023);
			if(i[11]) chip1.memory[k]={kernel[i+9],kernel[i+8]};
			else chip0.memory[k]={kernel[i+9],kernel[i+8]};
		end
		upload(34824);
		assert(loaded);
`ifndef TEST_IPC
		wait(characters==expected.len() && visible>=100 && reads>0);
		$display("PASS guest kernel, VGA text and mounted disk request");
		if($test$plusargs("shell")) begin
			wait(responded);
			repeat(120000) @(negedge cpu_clk);
			screen();
			report_reads();
			$display("PASS guest processed ver from input FIFO");
			`ifdef TEST_DISK_BOOT
			assert(observed_user && observed_trap && observed_walk);
			$display("PASS disk-loaded shell executed in user mode");
			`endif
			if($test$plusargs("probe")) begin
				wait(tested);
				report_reads();
				$display("PASS compact guest software on the integrated RTL");
			end
		end
		$finish;
`endif
	end
	initial begin
`ifdef TEST_IPC
		repeat(160000000) @(posedge cpu_clk);
`else
		repeat(120000000) @(posedge cpu_clk);
`endif
		$fatal(1,"timeout phase=%d mmio=%d characters=%d",phase,calls,characters);
	end
