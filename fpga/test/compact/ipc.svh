// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Observer only, except for the GUI input FIFO sequence. Each native
// admission is counted once. A window can cut across unfinished work.
`define CORE machine.soc.cpu
int ticks, dispatches, waits, frames, cpu_mmio, last_fb, first_frame;
int drag, next_drag, gfx_on;
int accelerated, divisions, products, overlap_ops, preds, corrections;
int fetch_stall, micro_ops, busy_pipe;

`ifdef TEST_CONTENTION
`include "contention.svh"
`include "fetch_profile.svh"

// Display flips can repeat a picture. Sample the actual two-pixel words
// selected by the scaler and count command processor publications separately.
task automatic report_picture;
	logic [63:0] digest, pair;
	int base, fd;
	base=scaler_fwd.FB_BASE[24:3];
	digest=64'hcbf29ce484222325;
	fd=0;
	if (frames==38 && $test$plusargs("capture")) begin
		fd=$fopen("afterglow.ppm","wb");
		assert(fd!=0);
		$fwrite(fd,"P6\n%0d %0d\n255\n",scaler_fwd.FB_WIDTH,scaler_fwd.FB_HEIGHT);
	end
	for (int y=0;y<scaler_fwd.FB_HEIGHT;y++)
		for (int x=0;x<scaler_fwd.FB_WIDTH/2;x++) begin
			pair=ram[base+y*(scaler_fwd.FB_STRIDE/8)+x];
			digest=(digest^pair)*64'h100000001b3;
			if (fd!=0) $fwrite(fd,"%c%c%c%c%c%c",pair[23:16],pair[15:8],pair[7:0],
				pair[55:48],pair[47:40],pair[39:32]);
		end
	if (fd!=0) $fclose(fd);
	$display("PICTURE f=%0d hash=%016x started=%0d published=%0d refused=%0d",
		frames,digest,machine.gfx.video.graphics.u_control.started,
		machine.gfx.video.graphics.u_control.published,machine.gfx.video.graphics.u_control.refusals);
endtask
`endif

task automatic execution_stats;
`ifdef TEST_CONTENTION
	contention_report();
	fetch_report();
`endif
	$display("DETAIL ticks=%0d mir=%0d fast=%0d mul=%0d div=%0d overlap=%0d pred=%0d miss=%0d fetch=%0d interlock=%0d",
		ticks,micro_ops,accelerated,products,divisions,overlap_ops,preds,corrections,fetch_stall,busy_pipe);
endtask

always @(posedge cpu_clk) if (!machine.reset && !machine.parked) begin
	ticks++;
	if (`CORE.admitted) dispatches++;
	if (`CORE.waiting) fetch_stall++;
`ifdef TEST_CONTENTION
	fetch_profile();
`endif
	if (`CORE.retire) micro_ops++;
`ifdef CONS32_SPLIT_NATIVE
	if (`CORE.pipe_issued) begin
		accelerated++;
		if (`CORE.integrated.pipe.divide) divisions++;
		if (`CORE.integrated.pipe.product) products++;
		if (!`CORE.integrated.pipe.empty) overlap_ops++;
	end
	if (`CORE.fetch_unit.resolve) begin
		preds++;
		if (`CORE.fetch_unit.correction) corrections++;
	end
	if (`CORE.pipe_busy && !`CORE.pipe_issued) busy_pipe++;
	assert(!`CORE.pipe_commit || (!`CORE.retire && `CORE.reg_fault==0));
	assert(!`CORE.pipe_pending || !(`CORE.take_irq || `CORE.issue));
`endif
	if (phase==7) waits++;
	if (machine.cpu_done && machine.csc.addr[31]) cpu_mmio++;
	if (scaler_fwd.FB_EN) begin
		if (!gfx_on || last_fb!=scaler_fwd.FB_BASE) begin
			frames++;
`ifdef TEST_CONTENTION
			if (f_trace!=0 && frames>=10) $fwrite(f_trace,"B %0d\n",frames);
			if ($test$plusargs("playback")) report_picture();
`endif
			execution_stats();
			if (frames==1) first_frame=ticks;
			$display("FB %d t=%d n=%d idle=%d pc=%x addr=%x",frames,ticks,dispatches,waits,
				`CORE.npc,scaler_fwd.FB_BASE);
			$fflush();
		end
		gfx_on=1;
		last_fb=scaler_fwd.FB_BASE;
	end
	if (ticks%1000000==0) begin
		execution_stats();
		$display("IPC t=%d n=%d idle=%d pc=%x phase=%d sectors=%d mmio=%d frames=%d",
			ticks,dispatches,waits,`CORE.npc,phase,reads,cpu_mmio,frames);
		if (ticks%20000000==0) screen();
		$fflush();
	end
	if ((frames>=($test$plusargs("playback") ? 38 : 14) && !$test$plusargs("drag")) || (drag==13 && ticks>next_drag)) begin
		$display("END t=%d n=%d idle=%d frames=%d drag=%d",ticks,dispatches,waits,frames,drag);
		$finish;
	end
	if (ticks>=145000000) $fatal(1,"timeout at %x, frames=%d drag=%d",`CORE.npc,frames,drag);
end

// Input coordinates use the 640x480 mouse grid even on the 1024x768 desktop.
always @(negedge cpu_clk) if ($test$plusargs("drag")) begin
	input_push=0;
	if (gfx_on && drag<13 && ticks>=next_drag && (drag>0 || (phase==7 && ticks>first_frame+2000000))) begin
		input_push=1;
		event_word=drag==1 ? 32'h03010001 : drag==12 ? 32'h03000001 :
			32'h02000000 | ((65+(drag>1 ? drag-1 : 0)*3)<<10) | (220+(drag>1 ? drag-1 : 0)*4);
		$display("DRAG %d t=%d n=%d idle=%d event=%x",drag,ticks,dispatches,waits,event_word);
		drag++;
		next_drag=ticks+(drag==13 ? 5000000 : 1000000);
	end
end
`undef CORE
