// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Substitute for the shell in the compact board simulation.
	wire hs,vs,de;
	wire [23:0] rgb;
	bit video_clk;
	always #19.53125 video_clk=!video_clk;
	int ticks, first_tick, requests, first_requests;
	int past_end, first_extra;
	wire [31:0] previous_pc={24'd0,machine.soc.cpu.native_count[6:0]-7'd1,1'b0};
	always @(negedge cpu_clk) if (!machine.reset && machine.soc.cpu.native_count!=0) begin
		assert(machine.soc.cpu.ir_address==previous_pc);
		assert(machine.soc.cpu.ir==(previous_pc==254 ? 1 : 0));
	end
	always @(posedge cpu_clk) begin
		ticks++;
		if (!machine.reset && phase==4) $fatal(1,"CPU fault at %h", machine.soc.cpu.pc);
		if (!machine.reset && machine.soc.cpu.prefetch_done) begin
			requests++;
			assert(machine.soc.cpu.bus_addr<=256 && machine.soc.cpu.bus_addr[1:0]==0);
			if (machine.soc.cpu.bus_addr==256) past_end++;
		end
		if (ticks>3000000) $fatal(1,"timeout at %x",machine.soc.cpu.pc);
	end
	initial begin
		int fd;
		string name;
		scaler_rev='0;
		if (!$value$plusargs("fixture=%s",name)) $fatal;
		fd=$fopen(name,"rb");
		if (!fd || $fread(bytes,fd)!=34824) $fatal;
		$fclose(fd);
		repeat(3) @(posedge cpu_clk);
		@(negedge clk_mem);
		cold=0;
		wait(initialized);
		@(negedge cpu_clk);
		upload(34824);
		assert(loaded);
		wait(machine.soc.cpu.native_count==1024);
		@(negedge cpu_clk);
		first_tick=ticks;
		first_requests=requests;
		first_extra=past_end;
		wait(machine.soc.cpu.native_count==33792);
		@(negedge cpu_clk);
		assert(machine.soc.cpu.ir_address==254 && machine.soc.cpu.ir==1);
		assert(machine.soc.cpu.a_regs[7]==33528);
		assert(requests-first_requests-(past_end-first_extra)==16384);
		$display("TRACE %0d sequential fall-through replies at byte 256, no execution there",
			past_end-first_extra);
		$display("PASS %s 32768 native slots %0d CPU cycles %0d fetch replies",name,
			ticks-first_tick,requests-first_requests);
		$finish;
	end
