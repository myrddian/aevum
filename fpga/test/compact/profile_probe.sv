// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Dump the compact graphics endpoint after initialization, before the first
// blank. A dash indicates no reply or data with no defined read meaning.
module profile_probe;
	import v2_review_pkg::*;
	bit clk,cpu_clk;
	bit power_reset=1,machine_reset=1;
	always #5 clk=!clk;
	initial begin
		#5 cpu_clk=1;
		forever #20 cpu_clk=!cpu_clk;
	end
	logic [1:0] command;
	logic [31:0] address,wdata;
	logic [3:0] lanes;
	wire [31:0] rdata;
	wire selected,ready,fault,initialized,irq6,irq9,irq10;
	wire [2:0] reason;
	ddram_rev_t ddram_rev;
	ddram_fwd_t ddram_fwd;
	scaler_rev_t scaler_rev;
	scaler_fwd_t scaler_fwd;
	cons32_video_port dut(.*);
	int fd;
	task automatic probe(input logic [31:0] addr, input logic [1:0] op=1,
		input logic [3:0] be=15, input logic [31:0] value=0);
		int edges;
		@(posedge cpu_clk);
		#1;
		command=op;
		address=addr;
		lanes=be;
		wdata=value;
		edges=0;
		#1;
		$fwrite(fd,"%08x,%d,%x,%08x,%d,",addr,op,be,value,selected);
		if (!selected) $fdisplay(fd,"-,-,-,-");
		else begin
			do begin
				@(posedge cpu_clk);
				edges++;
			end while(!ready);
			$fwrite(fd,"%0d,%d,%d,",edges,reason,fault);
			if (op==1 && !fault) $fdisplay(fd,"%08x",rdata);
			else $fdisplay(fd,"-");
		end
		#1;
		command=0;
	endtask

	task automatic retired;
		probe('hf0058ffc);
		probe('hf0059000);
		for (int i=0;i<4;i++) probe('hf0059414,1,4'd1<<i);
		probe('hf0059414,2,15,'h42424224);
		probe('hf0059414);
		probe('hf0059ffc);
		probe('hf005a000);
		probe('hf005c080);
		probe('hf005c0f0);
		probe('hf005c200);
		probe('hf005c2fc);
		probe('hf005e800);
		probe('hf005ed1c);
		probe('hf005ed20);
		probe('hf0252000);
		probe('hf0254000);
		probe('hf02a0000);
		probe('hf02ac000);
		probe('hf02b0000);
		probe('hf02b8000);
	endtask

	task automatic controls;
		probe('hf005c300);
		probe('hf005c304);
		probe('hf005c308);
		for (int i=0;i<4;i++) probe('hf005c360+4*i);
		probe('hf005c300,1,1);
		probe('hf005c300,2);
		probe('hf005c300,3);
		probe('hf005c301);
		probe('hf005c300,1,0);
		probe('hf005c30c);
		probe('hf005c30c,2,15,0);
		probe('hf005c010,2,15,4);
		probe('hf005c010);
		probe('hf0270000);
		probe('hf0270000,2,15,'h11223344);
		probe('hf005c34c);
	endtask

	task automatic memory;
		probe('hf0260000,2,15,'h44332211);
		probe('hf0260000,2,2,'h0000ab00);
		probe('hf0260000);
		probe('hf0260000,1,12);
		probe('hf0260000,1,5);
		probe('hf0264000,2,15,'h87654321);
		probe('hf0264000);
		probe('hf0265000);
		probe('hf0050000,2,15,'h123456);
		probe('hf0050000);
		probe('hf0258000,2,15,'h80040000);
		probe('hf0258000);
	endtask

	initial begin
		command=0;
		wdata=0;
		address=0;
		lanes=0;
		ddram_rev='0;
		scaler_rev='0;
		repeat(3) @(negedge cpu_clk);
		power_reset=0;
		machine_reset=0;
		wait(initialized);
		fd=$fopen("mister-compact-probes.csv","w");
		assert(fd!=0);
		$fdisplay(fd,"address,command,lanes,wdata,selected,port_edges,reason,fault,rdata");
		controls();
		retired();
		memory();
		$fclose(fd);
		$finish;
	end
	initial #30000000 $fatal(1,"timeout");
endmodule
