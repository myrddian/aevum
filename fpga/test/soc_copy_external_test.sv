// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Peer graphics RAM is external to this SoC. Replay that endpoint's real v12 replies.
module soc_copy_external_test #(parameter bit WITH_WAIT = 1);
	bit clk, reset = 1, cold = 1, irq, download, wr, ready, bus_fault;
	bit [26:0] file_address;
	bit [15:0] file_data;
	bit [31:0] rdata;
	bit [2:0] bus_refusal;
	wire loaded;
	wire [2:0] phase;
	wire [31:0] address, wdata;
	wire [1:0] command, waited;
	wire [3:0] lanes;
	cons32_single_soc #(.WITH_WAIT(WITH_WAIT)) soc (.*);
	always #5 clk = !clk;

	initial begin
		string path;
		int trace, img, lo, hi, cmd, addr, payload, mask, age, owner, q, reply, pc, state, status, progress;
		int edges = 0, writes = 0;
		bit internal_access, commands;
		int list_pc, events, expected_writes;
		commands = $value$plusargs("writes=%d",expected_writes);
		if (!$value$plusargs("image=%s",path)) $fatal(1,"missing image path");
		img = $fopen(path,"rb");
		if (!img) $fatal(1,"cannot open image");
		@(negedge clk);
		cold = 0;
		download = 1;
		wr = 1;
		for (int i = 0; i < 34824; i += 2) begin
			lo = $fgetc(img);
			hi = $fgetc(img);
			if (hi < 0) $fatal(1,"short image");
			file_address = 27'(i);
			file_data = {hi[7:0],lo[7:0]};
			@(negedge clk);
		end
		$fclose(img);
		download = 0;
		wr = 0;
		@(negedge clk);
		if (!loaded) $fatal(1,"microcode rejected");
		reset = 0;
		if (!$value$plusargs("trace=%s",path)) $fatal(1,"missing v12 trace path");
		trace = $fopen(path,"r");
		if (!trace) $fatal(1,"cannot open trace");
		while ($fscanf(trace,"%h %h %h %h %h %h %h %h %h %h %h %h",cmd,addr,payload,mask,age,
		               owner,q,reply,pc,state,status,progress) == 12) begin
			if (commands && $fscanf(trace,"%h %h",list_pc,events) != 2) $fatal(1,"short command trace");
			internal_access = owner == 1 && (addr >> 7) == (32'hf005e100 >> 7);
			ready = !internal_access && reply[0];
			bus_fault = !internal_access && reply[1];
			rdata = internal_access ? 32'hdeadbeef : q;
			@(posedge clk);
			if (command !== (internal_access ? 2'd0 : cmd[1:0]) || soc.list_owner !== (owner == 2) ||
			    (command != 0 && (address !== addr || lanes !== mask[3:0] || waited !== age[1:0])) ||
			    (command == 2 && wdata !== payload) || (internal_access && (!soc.cpu_ready ||
			    (cmd == 1 && soc.cpu_q !== q)))) $fatal(1,"v12 transaction at edge %0d",edges);
			if (owner == 2 && command == 2 && ready) writes++;
			@(negedge clk);
			if (commands && (soc.copy_enabled.port.sequencer.pc !== list_pc[12:0] ||
			    soc.copy_enabled.port.sequencer.events !== events[18:0]))
				$fatal(1,"list PC/events at edge %0d expected %d/%h got %d/%h",edges+1,list_pc,events,
				       soc.copy_enabled.port.sequencer.pc,soc.copy_enabled.port.sequencer.events);
			if (phase !== state[2:0] || soc.cpu.pc !== pc[11:0] ||
			    soc.copy_enabled.port.sequencer.state !== status[3:0] ||
			    soc.copy_enabled.port.sequencer.progress !== progress[18:0]) $fatal(1,"v12 state at edge %0d",edges);
			edges++;
		end
		if (!$feof(trace) || phase !== 3 || writes != (commands ? expected_writes : 128) ||
		    (!commands && soc.cpu.a_regs[200] !== 32'ha55a0033))
			$fatal(1,"v12 terminal state");
		$display("SoC with C v12 responder: %0d edges through HALT, %0d writes",edges,writes);
		$finish;
	end
endmodule
