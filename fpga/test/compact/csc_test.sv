// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module csc_test #(parameter bit BLOCK=0, parameter integer RAM_BITS=24);
	localparam logic [31:0] LIMIT=32'd1<<RAM_BITS;
	localparam logic [31:0] CLEAN_WORD=RAM_BITS==25 ? 32'h0101000c : 32'h1000c;
	localparam logic [31:0] OTHER_BANK=RAM_BITS==25 ? 32'h01004014 : 32'h6014;
	bit clk_c, cold=1, guest_reset=1;
	always #5 clk_c=!clk_c;
	bit [1:0] cpu_cmd;
	bit [31:0] cpu_addr;
	bit [3:0] cpu_lanes;
	bit [31:0] cpu_wdata;
	bit cpu_snoop_ready;
	wire cpu_probe,cpu_probe_clean,cpu_snoop_line;
	bit cpu_probe_dirty,cpu_dirty;
	bit [3:0] cpu_probe_mask;
	bit [127:0] cpu_probe_data;
	bit [RAM_BITS-12:0] cpu_probe_tag;
	bit cpu_run;
	bit cpu_grant;
	bit cpu_done;
	bit [31:0] cpu_rdata;
	wire [95:0] cpu_extra_rdata;
	wire [3:0] cpu_line_mask;
	bit cpu_fault;
	bit [2:0] cpu_reason;
	bit cpu_irq;
	bit cpu_snoop_valid;
	bit [31:0] cpu_snoop_addr;
	bit mem_req, mem_burst;
	bit [95:0] mem_extra_wdata,mem_extra_rdata;
	bit mem_write;
	bit [31:0] mem_addr;
	bit [3:0] mem_lanes;
	bit [31:0] mem_wdata;
	bit mem_rom_upload;
	bit mem_done;
	bit mem_fault;
	bit [31:0] mem_rdata;
	bit mem_initialized;
	bit [15:0] mmio_addr;
	bit [31:0] mmio_wdata;
	bit [3:0] mmio_lanes;
	bit mmio_write;
	bit slot0_sel;
	bit [31:0] slot0_rdata;
	bit [1:0] slot0_status;
	bit slot1_sel;
	bit [31:0] slot1_rdata;
	bit [1:0] slot1_status;
	bit slot2_sel;
	bit [31:0] slot2_rdata;
	bit [1:0] slot2_status;
	bit slot3_sel;
	bit [31:0] slot3_rdata;
	bit [1:0] slot3_status;
	bit gfx_aux_irq6;
	bit gfx_aux_irq9;
	bit gfx_aux_irq10;
	bit gfx_aux_initialized;
	bit snd_aux_irq5;
	bit disk_aux_advance;
	bit disk_aux_irq3;
	bit sys_aux_advance;
	bit [5:0] sys_aux_events;
	bit sys_aux_irq;
	bit boot_req;
	bit boot_rom_upload;
	bit [31:0] boot_addr;
	bit [3:0] boot_lanes;
	bit [31:0] boot_wdata;
	bit boot_done;
	bit boot_fault;
	bit sup_quiesce;
	bit sup_quiesced;
	bit sup_start_ready;
	cons32_csc #(.BURSTS(BLOCK),.RAM_BITS(RAM_BITS)) dut(.*);
	wire [3:0] sel={slot3_sel,slot2_sel,slot1_sel,slot0_sel};
	int count, completions;
	always @(posedge clk_c) begin
		assert($onehot0(sel));
		assert(!(mem_req && |sel));
		if (cpu_done) completions<=completions+1;
		if (!BLOCK && cpu_grant && cpu_cmd!=0 && (cpu_addr[31:RAM_BITS]!=0 || cpu_addr[1:0]!=0 ||
				cpu_lanes==0 || cpu_cmd==3)) assert(!mem_req);
	end
	task automatic tick;
		// Drive the registered payload before the falling cache edge.
		@(posedge clk_c);
		#1;
	endtask
	task automatic issue(input [1:0] cmd,input [31:0] addr,input [3:0] lanes,
			input [31:0] data='h12345678);
		while(!cpu_grant) tick();
		cpu_addr=addr;
		cpu_lanes=lanes;
		cpu_cmd=cmd;
		cpu_wdata=data;
		tick();
		assert(cpu_done ? cmd==1 && (addr>>RAM_BITS)==0 && (!mem_req || (BLOCK && !mem_write)) : !cpu_grant);
		cpu_cmd=0;
		cpu_addr=~addr;
		cpu_wdata=0;
		cpu_lanes=0;
		if (!cpu_done) tick();
		count++;
	endtask
	task automatic check_reply(input bit fault, input [2:0] reason, input [31:0] value,
			input bit credit=0);
		assert(cpu_done && cpu_grant==credit && !mem_req && sel==0);
		assert(cpu_fault==fault && cpu_reason==reason && cpu_rdata==value)
			else $fatal(1,"transaction %0d got %b %h %h",count,cpu_fault,cpu_reason,cpu_rdata);
		tick();
		assert(!cpu_done && completions==count);
	endtask
	task automatic device(input [31:0] addr,input [15:0] wordno,input [1:0] slot,input [1:0] status);
		issue(1,addr,15);
		assert(sel==(1<<slot));
		// A stale reply from an unselected slot must never complete the request.
		if (slot==0) slot1_status=3; else slot0_status=3;
		repeat(13) begin
			tick();
			assert(sel==0 && !cpu_done && !cpu_grant && !mem_req);
			assert(!mmio_write && mmio_lanes==15 && mmio_addr==wordno && mmio_wdata=='h12345678);
		end
		{slot3_status,slot2_status,slot1_status,slot0_status}={6'd0,status}<<(slot*2);
		tick();
		{slot3_status,slot2_status,slot1_status,slot0_status}=0;
		check_reply(status==3,status==2 ? 4 : 0,status==3 ? 0 : status==2 ? '1 : 'hface0004);
	endtask
	task automatic memory(input [1:0] cmd,input [31:0] addr,input [3:0] lanes,input bit fail);
		issue(cmd,addr,lanes);
		repeat (4) begin
			assert(mem_req && !cpu_done && !cpu_grant && sel==0 && mem_addr==addr);
			assert(mem_write==(cmd==2) && mem_lanes==(cmd==2 ? lanes : 15));
			tick();
		end
		mem_rdata='h89abcdef;
		mem_fault=fail;
		mem_done=1;
		tick();
		mem_done=0;
		mem_fault=0;
		check_reply(fail,0,fail || cmd==2 ? 0 : 'h89abcdef);
	endtask
	// Consume one reply and present the next request at the same edge.
	task automatic follow(input [31:0] value,input [31:0] addr);
		assert(cpu_done && cpu_grant && cpu_rdata==value && !cpu_fault && cpu_reason==0);
		cpu_cmd=1;
		cpu_addr=addr;
		cpu_lanes=15;
		tick();
		assert(!cpu_done && !cpu_grant && completions==count && !mem_req);
		cpu_cmd=0;
		cpu_addr=0;
		tick();
		count++;
	endtask
	// Check the edge of acceptance as well as the eventual response.
	task automatic ram_latency;
		cpu_cmd=2;
		cpu_lanes=15;
		cpu_addr='h800;
		cpu_wdata='h77443322;
		mem_done=1;
		@(negedge clk_c);
		#1;
		assert(cpu_grant && mem_req && mem_write && mem_addr=='h800 && mem_wdata=='h77443322);
		tick();
		cpu_cmd=0;
		mem_done=0;
		count++;
		check_reply(0,0,0);
		cpu_cmd=1;
		cpu_lanes=5;
		tick();
		cpu_cmd=0;
		count++;
		check_reply(0,0,'h00440022);
		// A first-edge store fault cannot replace the prior word.
		cpu_cmd=2;
		cpu_lanes=15;
		cpu_wdata=0;
		mem_done=1;
		mem_fault=1;
		tick();
		cpu_cmd=0;
		mem_done=0;
		mem_fault=0;
		count++;
		check_reply(1,0,0);
		issue(1,'h800,15);
		check_reply(0,0,'h77443322,1);
		// A tag conflict starts MEM on acceptance and holds the address.
		cpu_cmd=1;
		cpu_addr='h2800;
		cpu_lanes=15;
		@(negedge clk_c);
		#1;
		assert(cpu_grant && mem_req && !mem_write && mem_addr=='h2800);
		tick();
		cpu_cmd=0;
		cpu_addr='hf005a004;
		repeat(4) begin
			tick();
			assert(mem_req && mem_addr=='h2800 && !cpu_done && !cpu_grant);
		end
		mem_done=1;
		mem_rdata='h11223344;
		tick();
		mem_done=0;
		count++;
		check_reply(0,0,'h11223344);
		$display("PASS RAM acceptance, masked hit, failed store and stalled miss");
	endtask
	task automatic stream;
		memory(1,'h104,15,0);
		memory(2,'h100,15,0);
		issue(1,'h100,15);
		follow('h12345678,'h104);
		follow('h89abcdef,'h108);
		repeat(6) begin
			assert(mem_req && mem_addr=='h108 && !mem_write && !cpu_grant && !cpu_done);
			tick();
		end
		mem_done=1;
		mem_fault=1;
		tick();
		mem_done=0;
		mem_fault=0;
		check_reply(1,0,0);
		memory(1,LIMIT-4,15,0);
		issue(1,LIMIT-4,15);
		check_reply(0,0,'h89abcdef);
		issue(1,'h100,15);
		assert(cpu_done && cpu_grant);
		sup_quiesce=1;
		#1;
		check_reply(0,0,'h12345678);
		assert(!sup_quiesced && !cpu_grant);
		tick();
		assert(sup_quiesced && !cpu_grant);
		sup_quiesce=0;
		tick();
		$display("PASS sequential RAM hits, held miss and fault, last RAM word and BOOT exclusion");
	endtask
	task automatic list_word(input [31:0] address, input [31:0] value=0);
		while (!mem_req) begin
			assert(!cpu_grant && !cpu_done);
			tick();
		end
		assert(!mem_write && mem_addr==address);
		mem_rdata=value;
		mem_done=1;
		tick();
		mem_done=0;
		assert(!cpu_done && !cpu_grant);
		tick();
		assert(cpu_grant);
	endtask
	task automatic arbitration;
		// Run a one-instruction list from 0x300. A CPU cache hit between
		// the two words of END must yield on its return edge.
		issue(2,'hf005e100,15,'h300);
		check_reply(0,0,0);
		issue(2,'hf005e104,15,1);
		check_reply(0,0,0);
		issue(2,'hf005e124,15,1);
		check_reply(0,0,0);
		list_word('h300);
		issue(1,'h100,15);
		check_reply(0,0,'h12345678);
		list_word('h304);
		issue(1,'hf005e128,15);
		check_reply(0,0,9);
		issue(1,'h100,15);
		check_reply(0,0,'h12345678,1);
		$display("PASS pending DMA takes the next turn, CPU hit credit resumes after END");
	endtask
	`include "csc_copy.svh"
	task automatic dirty_handoff;
		repeat(3) tick();
		cold=0;
		guest_reset=0;
		gfx_aux_initialized=1;
		mem_initialized=1;
		cpu_run=1;
		slot0_rdata='hface0004;
		slot1_rdata='hface0004;
		slot2_rdata='hface0004;
		slot3_rdata='hface0004;
		while(!sup_start_ready) tick();
		// A failed clean cannot discard the only current copy of a word.
		cpu_dirty=1;
		sup_quiesce=1;
		tick();
		for (int k=0;k<3;k++) begin
			assert(cpu_probe && cpu_snoop_addr==4*k && !mem_req && !sup_quiesced);
			tick();
		end
		cpu_probe_tag=CLEAN_WORD[RAM_BITS-1:11];
		cpu_probe_data[127:96]=32'hca11face;
		cpu_probe_dirty=1;
		repeat (3) begin
			tick();
			assert(cpu_probe && !cpu_probe_clean && !cpu_grant && !sup_quiesced);
			assert(mem_req && mem_write && !mem_burst && mem_addr==CLEAN_WORD);
			assert(mem_lanes==15 && mem_wdata==32'hca11face);
		end
		mem_done=1;
		mem_fault=1;
		tick();
		assert(!cpu_probe_clean && mem_req && mem_addr==CLEAN_WORD && !sup_quiesced);
		mem_done=0;
		mem_fault=0;
		tick();
		assert(mem_req && mem_addr==CLEAN_WORD && !cpu_probe_clean);
		mem_done=1;
		@(negedge clk_c);
		assert(cpu_probe_clean && !sup_quiesced);
		tick();
		mem_done=0;
		cpu_probe_dirty=0;
		cpu_dirty=0;
		tick();
		assert(!sup_quiesced && !mem_req && !cpu_grant);
		tick();
		assert(sup_quiesced && !mem_req && !cpu_grant);
		sup_quiesce=0;
		tick();
		$display("PASS dirty handoff waits for successful full-word write");
	endtask

	initial begin
		dirty_handoff();
		if (BLOCK) begin
			line_cases();
			block_cases();
			$finish;
		end
		issue(1,'hf005d000,15); check_reply(0,0,LIMIT);
		issue(1,'hf005e018,15); check_reply(0,0,24);
		issue(2,'hfffe0000,15); check_reply(1,0,0);
		issue(1,LIMIT+'h5a004,15); check_reply(1,0,0);
		if (RAM_BITS==25) begin
			memory(2,'h0105a004,15,0);
			memory(1,'h0005a004,15,0);
			memory(1,'h0105a004,15,0);
			$display("PASS independent bit 24 RAM tags, top word and out-of-range fault");
		end
		issue(1,'hf005a002,15); check_reply(1,0,0);
		issue(1,'hf005b000,0); check_reply(1,0,0);
		issue(1,'hf005b000,1); check_reply(0,2,255);
		issue(3,'hf005c300,15); check_reply(1,0,0);
		issue(1,'hf005c338,15); check_reply(1,0,0);
		issue(1,'hf005e800,15); check_reply(0,6,'1);
		device('hf005c300,'h20c0,0,1);
		for (int i=0;i<8;i++) device('hf005c370+4*i,'h20dc+i,0,1);
		issue(1,'hf005c390,15); check_reply(1,0,0);
		issue(1,'hf105c38c,15); check_reply(1,0,0);
		device('hf027fffc,'hc000,0,3);
		device('hf005b620,'h188,1,1);
		device('hf00541fc,127,2,2);
		device('hf005420c,131,2,1);
		device('hf005422c,139,2,1);
		issue(1,'hf0054230,15); check_reply(1,0,0);
		device('hf005a004,'h2801,3,1);
		memory(2,'h5a004,15,0);
		issue(1,'h5a004,3); check_reply(0,0,'h5678);
		memory(2,'h5a004,2,0);
		memory(1,'h5a004,15,0);
		memory(1,'h5c004,15,1);
		issue(1,'h5a004,15); check_reply(0,0,'h89abcdef,1);
		memory(1,'h5c004,15,0);
		memory(1,'h5a004,15,0);
		memory(1,'hfffffffc,15,0);
		ram_latency();
		stream();
		arbitration();
		download(0);
		download(1);
		issue(2,'hf0054200,15);
		sup_quiesce=1;
		cpu_run=0;
		assert(slot2_sel && mmio_write);
		repeat(8) begin
			tick();
			assert(!slot2_sel && !sup_quiesced && !cpu_grant && disk_aux_advance);
		end
		slot2_status=1;
		tick();
		slot2_status=0;
		check_reply(0,0,0);
		assert(!sup_quiesced && !cpu_grant);
		tick();
		assert(sup_quiesced && !cpu_grant);
		boot_req=1;
		boot_rom_upload=1;
		boot_lanes=15;
		boot_addr='hfffe0000;
		tick();
		assert(mem_req && mem_write && mem_rom_upload && mem_addr==boot_addr);
		mem_done=1;
		#1;
		assert(boot_done && !boot_fault);
		tick();
		mem_done=0;
		boot_req=0;
		sup_quiesce=0;
		assert(!sup_start_ready);
		tick();
		assert(!cpu_grant);
		$display("PASS %0d CSC transactions, all slots, static faults, held replies, cache, drain and boot",count);
		$finish;
	end
	initial #250000 $fatal(1,"CSC timeout");
endmodule
