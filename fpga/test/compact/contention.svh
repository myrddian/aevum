// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Passive counters. Cumulative snapshots at frame flips permit subtraction
// without a counter reset crossing a clock boundary. Peaks reset on FB 2.
`define RAM machine.ram
`define GUS machine.sound.audio.samples.engine
int unsigned p_reads,p_writes,p_wait,p_max,p_late,p_delay,p_total,p_slow,p_collide,p_first;
int unsigned m_clock,m_read,m_write,m_ahead,m_dma,m_lost,m_same,m_delay,m_pcm_block,m_pre_block;
int unsigned a_tick,a_feed,a_change,a_nonzero,a_start,a_max,a_scans,a_total,a_miss,a_flags;
int unsigned d_read,d_write,s_read,s_write,s_refresh,c_denied,c_hit,c_issue,c_busy;
int unsigned window_mem,window_cpu;
int unsigned c_stores,c_victims,c_io,c_gfx,c_audio,c_reads,c_writes,c_ifetch,c_start,c_compute;
bit p_pending, a_active;
logic [1:0] last_owner;
logic [31:0] last_audio;
always @(posedge clk_mem) if (!machine.reset && !machine.parked) begin
	m_clock++;
	if (frames>=2 && window_mem==0) begin
		window_mem=m_clock;
		p_max=0;
		p_slow=0;
	end
	if (machine.pcm_valid && `RAM.guest && !`RAM.hit) m_same++;
	if (machine.pcm_valid && !machine.pcm_accept) begin
		p_delay++;
		if (!machine.pcm_write) begin
			p_wait++;
			if (`RAM.guest && !`RAM.hit && `RAM.accepted) p_collide++;
			if (`RAM.reading || (!`RAM.idle && last_owner==1)) m_delay++;
			if (`RAM.refilling) m_pre_block++;
		end
	end
	if (machine.pcm_accept) begin
		if (machine.pcm_write) p_writes++;
		else begin
			p_reads++;
			if (p_delay!=0) p_late++;
			if (p_delay>p_max) p_max=p_delay;
			p_first=m_clock-p_delay;
			p_pending=1;
		end
		p_delay=0;
	end
	if (machine.pcm_reply && p_pending) begin
		p_pending=0;
		p_total+=m_clock-p_first;
		if (m_clock-p_first>p_slow) p_slow=m_clock-p_first;
	end
	if (`RAM.busy && !`RAM.reading && !`RAM.refilling &&
		(`RAM.pcm_read || (!`RAM.idle && last_owner==2))) m_pcm_block++;
	if (`RAM.accepted) begin
		if (`RAM.pcm) begin
			last_owner=2;
			if (`RAM.guest && !`RAM.hit) m_lost++;
		end else if (`RAM.speculate) begin
			last_owner=3;
			m_ahead++;
		end else begin
			last_owner=1;
			if (`RAM.store) m_write++; else m_read++;
			if (machine.csc.from_list) m_dma++;
		end
	end
end

always @(posedge clk) if (!machine.reset && !machine.parked) begin
	case ({ras_n,cas_n,we_n})
		3'b101: s_read+=4;
		3'b100: s_write+=2;
		3'b001: s_refresh++;
		default: ;
	endcase
end
always @(posedge gfx_clk) if (!machine.reset && !machine.parked) begin
	if (ddram_fwd.DDRAM_RD) d_read+=ddram_fwd.DDRAM_BURSTCNT*8;
	if (ddram_fwd.DDRAM_WE) d_write+=$countones(ddram_fwd.DDRAM_BE);
end
always @(posedge cpu_clk) if (!machine.reset && !machine.parked) begin
	if (frames>=2 && window_cpu==0) begin
		window_cpu=ticks;
		a_max=0;
	end
	if (`GUS.tick) begin
		if (a_active) a_miss++;
		a_tick++;
		a_active=1;
		a_start=ticks;
		if ({audio_left,audio_right}!=0) a_nonzero++;
		if ({audio_left,audio_right}!=last_audio) a_change++;
		last_audio={audio_left,audio_right};
	end
	if (`GUS.feed) begin
		a_feed++;
		a_flags|=1<<`GUS.index;
	end
	if (a_active && `GUS.state==12 && !`GUS.busy) begin
		a_active=0;
		a_scans++;
		a_total+=ticks-a_start;
		if (ticks-a_start>a_max) a_max=ticks-a_start;
	end
	if (machine.soc.cpu.data_hit) c_hit++;
	if (machine.soc.cpu.start_own) c_issue++;
	// Use the same wait classification as the fixed-work profiler.
	// CPU response capture consumes no CSC wait cycle.
	if (`CORE.store_hit) c_stores++;
	if (`CORE.evicting && `CORE.bus_done && !`CORE.failed) c_victims++;
	if (`CORE.executing && `CORE.await_operand && !`CORE.retire) c_compute++;
	if (`CORE.executing && `CORE.own_needed && !`CORE.retire &&
		!`CORE.await_operand && !`CORE.own_done && !`CORE.waiting &&
		!`CORE.store_hit && !`CORE.data_hit) begin
		if (`CORE.start_own) c_start++;
		else if (`CORE.fetching) c_ifetch++;
		else if (`CORE.bus_addr[31:24]!=0) begin
			c_io++;
			if (machine.slot0_sel) c_gfx++;
			if (machine.slot1_sel) c_audio++;
		end else if (`CORE.bus_command==2) c_writes++;
		else c_reads++;
		c_busy++;
		if (machine.soc.cpu.deny_own && machine.soc.cpu.bus_command==0) c_denied++;
	end
end

task automatic contention_report;
	$display("DATA f=%0d stores=%0d victims=%0d issue=%0d ifetch=%0d read=%0d write=%0d ",
		frames,c_stores,c_victims,c_start,c_ifetch,c_reads,c_writes,
		"io=%0d gfx=%0d audio=%0d compute=%0d",
		c_io,c_gfx,c_audio,c_compute);
	$display("RAM f=%0d t=%0d mem=%0d read=%0d write=%0d ahead=%0d dma=%0d ",
		frames,ticks,m_clock,m_read,m_write,m_ahead,m_dma,
		"pinR=%0d pinW=%0d refresh=%0d ddrR=%0d ddrW=%0d",
		s_read,s_write,s_refresh,d_read,d_write);
	$display("PCM f=%0d reads=%0d writes=%0d delayed=%0d wait=%0d max=%0d latency=%0d ",
		frames,p_reads,p_writes,p_late,p_wait,p_max,p_total,
		"slow=%0d competing=%0d lost=%0d won=%0d guestBusy=%0d aheadBusy=%0d pcmBusy=%0d",
		p_slow,m_same,p_collide,m_lost,m_delay,m_pre_block,m_pcm_block);
	$display("GUS f=%0d samples=%0d feeds=%0d scans=%0d nonzero=%0d changes=%0d voices=%0d cycles=%0d ",
		frames,a_tick,a_feed,a_scans,a_nonzero,a_change,a_flags,a_total,
		"max=%0d miss=%0d hit=%0d issue=%0d wait=%0d deny=%0d",
		a_max,a_miss,c_hit,c_issue,c_busy,c_denied);
endtask
`undef RAM
`undef GUS
