// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Sample one demand per dispatched instruction, before any retry. An
// incorrect predicted PC is not a demand for the eventual target.
`define FE `CORE.fetch_unit
`define IC `CORE.fetch_unit.cached.cache
int unsigned f_head, f_full, f_wide, f_tail, f_fill, f_req, f_shared, f_line, f_redirect;
int unsigned f_at_once, f_head_wait, f_tail_wait, f_other, f_overlap;
int unsigned f_issue, f_grant, f_access, f_memory, f_return, f_noport;
int unsigned f_hole, f_kill, f_late, f_direct;
bit f_tried, f_first, f_second;
// The synchronous tag lookup returns one clock after a CPU store.
bit f_store;
always @(posedge cpu_clk) f_store<=!machine.reset && `IC.written;
wire f_evict=(`IC.ways[0].kill0 && `IC.ways[0].live[`IC.address0[9:4]]) ||
	(`IC.ways[1].kill0 && `IC.ways[1].live[`IC.address0[9:4]]);
int f_trace;
initial if ($test$plusargs("fetch_trace")) begin
	f_trace=$fopen("fetch.trace","w");
	assert(f_trace!=0);
end

task automatic fetch_profile;
	bit a,b,look,first_try;
	look=`FE.dispatch && !`FE.invalidate && !`FE.interrupt_pending;
	first_try=look && !f_tried;
	a=f_tried ? f_first : (|`IC.hit0);
	b=f_tried ? f_second : (|`IC.hit1);
	if (first_try) begin
		f_tried=1;
		f_first=a;
		f_second=b;
	end
	if (`CORE.admitted) begin
		if (!`CORE.waiting) f_at_once++;
		if (a) f_head++;
		if (a && (!`FE.wide || b)) f_full++;
		if (`FE.wide) begin
			f_wide++;
			if (b) f_tail++;
		end
	end
	if (`CORE.load_mir || `FE.invalidate || `CORE.fatal) f_tried=0;
	if (`IC.install) f_fill++;
	if (machine.csc.cpu_accept && (`CORE.fetching || machine.soc.inflight)) begin
		f_req++;
		if (machine.csc.fast_ram && machine.csc.fast_hit) f_shared++;
		if (machine.csc.fast_ram && !machine.csc.fast_hit) f_line++;
	end
	// Charge the failed dispatch edge that sets waiting. Its matching
	// registered wait is visible one clock later, including a successful retry.
	if (`CORE.native_step && !`CORE.load_mir && !`CORE.fatal) begin
		if (`FE.correction) f_redirect++;
		else if (!look || `FE.complete_slot) f_other++;
		else begin
			if (`FE.queued==0) f_head_wait++; else f_tail_wait++;
			if (`CORE.prefetch_done) f_return++;
			else if (`CORE.fetching && machine.csc.cpu_accept && !machine.soc.inflight) f_access++;
			else if (`CORE.fetching && machine.csc.mem_req) f_memory++;
			else if (`CORE.fetching) f_grant++;
			else if (`CORE.prefetch_request && `CORE.bus_unit.allow_prefetch &&
				!`CORE.start_own && `CORE.free_after_sample) f_issue++;
			else f_noport++;
		end
	end
	if (`CORE.waiting && `CORE.pipe_busy) f_overlap++;
	if (f_store && f_evict) f_kill++;
	if (first_try && !a && `CORE.fetching) f_late++;
	if (first_try && !a && `CORE.prefetch_done) f_direct++;
	if (`CORE.waiting && `CORE.host_hold) f_hole++;
	if (f_trace!=0 && frames>=10) begin
		if (`CORE.admitted)
			$fwrite(f_trace,"A %x %x %x\n",`FE.front,`FE.opcode,{`CORE.waiting,`FE.wide,a,b});
		if (`IC.install) $fwrite(f_trace,"F %x\n",`IC.bus_addr);
		if (`IC.written) $fwrite(f_trace,"S %x\n",`IC.snoop_addr);
		if (`IC.dma) $fwrite(f_trace,"D %x\n",`IC.external_addr);
	end
endtask
task automatic fetch_report;
	$display("L1 f=%0d t=%0d native=%0d immediate=%0d head=%0d full=%0d wide=%0d tail=%0d ",
		frames,ticks,dispatches,f_at_once,f_head,f_full,f_wide,f_tail,
		"fills=%0d requests=%0d shared=%0d line=%0d killed=%0d late=%0d arriving=%0d",
		f_fill,f_req,f_shared,f_line,f_kill,f_late,f_direct);
	$display("LOSS f=%0d t=%0d waits=%0d redirect=%0d other=%0d head=%0d tail=%0d ",
		frames,ticks,fetch_stall,f_redirect,f_other,f_head_wait,f_tail_wait,
		"issue=%0d accept=%0d memory=%0d reply=%0d grant=%0d noport=%0d overlap=%0d held=%0d",
		f_issue,f_access,f_memory,f_return,f_grant,f_noport,f_overlap,f_hole);
endtask
`undef FE
`undef IC
