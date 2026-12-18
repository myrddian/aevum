// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module vr_control (
	`include "control_ports.svh"
);
	localparam bit SINGLE=1;
	localparam [2:0] NONE=0, CTRL=1, EDIT=2, COP=3, COMP=4, RETIRED=5, PAL=6, FIFO=7;
	// Only the address claim returns immediately. Capture the complete beat
	// in the graphics clock domain before any local device can act on it.
	v2_review_pkg::guest_fwd_t beat;
	always_ff @(posedge clk)
		if(reset) beat<='0;
		else beat<=guest_fwd;
	wire [31:0] a=beat.address, d=beat.wdata;
	wire [3:0] lanes=beat.lanes;
	wire wr=beat.command==2;
	wire [15:0] lo=a[15:0];
	wire [11:0] off=a[11:0];
	wire [14:0] wi={1'b0,a[15:2]};
	wire [31:0] mask={{8{lanes[3]}},{8{lanes[2]}},{8{lanes[1]}},{8{lanes[0]}}};
	// The local reset pipe asserts reset before any pending beat can commit.
	// Sample the six completion levels only at startup. The high state bit
	// is the registered permission for both MMIO and refresh ticks.
	localparam logic [1:0] RESET=2'b00, INITIALISING=2'b01, RUNNING=2'b10;
	(* preserve *) logic [1:0] startup_state;
	wire startup_done=startup_fwd.initialized && scrub_fwd.initialized &&
		editing_rev_initialized && copper_bus_rev_initialized && compose_bus_rev_initialized &&
		palette_bus_rev.initialized;
	always_ff @(posedge clk or posedge reset) begin
		if (reset) startup_state<=RESET;
		else case (startup_state)
			RESET: startup_state<=INITIALISING;
			INITIALISING: if (startup_done) startup_state<=RUNNING;
			RUNNING: startup_state<=RUNNING;
			default: startup_state<=RESET;
		endcase
	end
	wire running=startup_state[1];
	logic [2:0] target;
	logic [14:0] idx;
	logic mem,readonly,writeonly,badvalue;
	logic [31:0] rd;
	logic [1:0] ctl,cs,us;
	logic front;
	logic [31:0] frames,serial,verdict,active_id,started,published,refusals,denied,shown_id;
	logic [31:0] dest,length,remain;
	logic [2:0] result;
	logic [4:0] level;
	logic phase,saved,have_active,delay_issue,lost;
	logic [1:0] job_status;
	logic job_executing, job_cancel, has_result;
	logic [31:0] job_token, job_error, dl_remaining, dl_left, dl_first, dl_length;
	logic [4:0] dl_level;
	wire [31:0] dl_word;
	wire job_live=job_status!=0 || download_busy;
	wire run=dispatch_rev.running && !job_live;
	logic list_error;
	wire bad_run=SINGLE && !job_live && dispatch_rev.complete && validation_fwd.event_kind==0 &&
				 validation_fwd.data[31];
	wire [1:0] fs=run ? 2'd1 : saved ? 2'd2 : 2'd0;
	// Severe faults latch until the engines are reset: a CP engine error after
	// it retires, an upload drain rejection or a scanout fault (ADR 0070).
	wire fault_now=dispatch_rev.failed || upload_rev.fault || picture_fwd.fault;
	// Both the bus claim and local select use the same address map.
	function automatic logic [2:0] decode(input logic [31:0] address);
		logic [15:0] low;
		low=address[15:0];
		decode=NONE;
		case(address[31:16])
			16'hf005: begin
				if(low<'h400) decode=PAL;
				else if((low>='h9000 && low<'ha000) || (low>='he800 && low<'hed20))
					decode=RETIRED;
				else case(low)
					'hc010: decode=COMP;
					'hc09c,'hc0a0: decode=COP;
					'hc008,'hc0b0,'hc300,'hc304,'hc308,'hc30c,
					'hc310,'hc314,'hc318,'hc31c,'hc320,'hc324,'hc328,'hc32c,
					'hc330,'hc334,'hc33c,'hc340,'hc344,'hc348,'hc34c,'hc350,
					'hc354,'hc360,'hc364,'hc368,'hc36c,'hc370,
					'hc374,'hc378,'hc37c,'hc380,'hc384,'hc388,'hc38c: decode=CTRL;
					default: begin
						if((low>='hc080 && low<'hc090) || (low>='hc0f0 && low<'hc0f8) ||
							(low>='hc200 && low<'hc2fc)) decode=RETIRED;
					end
				endcase
			end
			16'hf025: begin
				if((low>='h2000 && low<'h2400) || (low>='h4000 && low<'h8000)) decode=RETIRED;
				else if(low>='h8000 && low<'hc000) decode=COP;
			end
			16'hf026: if(low<'h5000) decode=EDIT;
			16'hf027: decode=FIFO;
			16'hf02a: if(low<'hc000) decode=RETIRED;
			16'hf02b: if(low<'h8000) decode=RETIRED;
			default: ;
		endcase
	endfunction
	assign guest_rev.selected=guest_fwd.command!=0 && decode(guest_fwd.address)!=NONE;
	assign target=decode(a);
	always_comb begin
		idx=0; mem=0; readonly=0; writeonly=0; badvalue=0; rd=0;
		case(target)
			PAL: begin idx=wi; mem=1; end
			COMP: begin idx=4096; badvalue=d>1; end
			COP: begin
				if(a[31:16]==16'hf025) begin mem=1; idx=wi-8192; end
				else if(off=='h09c) begin idx=4096; badvalue=d>3; end
				else begin idx=4097; readonly=1; end
			end
			EDIT: begin idx=lo<'h4000 ? 1024+wi : wi-4096; mem=1; end
			FIFO: writeonly=1;
			CTRL: begin
				readonly=1;
				case(off)
					'h008: rd=frames;
					'h0b0: begin readonly=0; writeonly=1; badvalue=d!=1; end
					'h300: rd=2;
					'h304: begin rd[1:0]=ctl; readonly=0; badvalue=d>7; end
					'h308: begin
						rd[1:0]=fs; rd[5:4]=cs; rd[12]=front;
						rd[9]=list_error; rd[10]=SINGLE; rd[11]=lost;
					end
					'h30c: begin readonly=0; writeonly=1; badvalue=d!=1; end
					'h310: rd=serial;
					'h314: rd=verdict;
					'h318,'h328,'h32c: rd=0;
					'h31c: rd=active_id;
					'h320: rd=started;
					'h324: rd=published;
					'h330: rd=refusals;
					'h334: rd=denied;
					'h33c: rd=shown_id;
					'h340: begin rd=dest; readonly=0; end
					'h344: begin rd=length; readonly=0; end
					'h348: begin readonly=0; writeonly=1; badvalue=d!=1 && d!=2; end
					'h34c: begin rd[1:0]=us; rd[6:4]=result; end
					'h350: rd=remain;
					'h354: rd[4:0]=level;
					'h360: rd=65536;
					'h364: rd=16384;
					'h368: rd=32768;
					'h36c: rd=16777216;
					'h370: rd=31;
					'h374: begin rd=job_status; readonly=0; badvalue=d>1; end
					'h378: rd=job_token;
					'h37c: begin rd=job_error; readonly=0; end
					'h380: begin rd=dl_remaining; readonly=0; end
					'h384: begin rd=dl_left; readonly=0; end
					'h388: rd=dl_level;
					'h38c: rd=dl_word;
					default: ;
				endcase
			end
			default: ;
		endcase
	end
	logic [1:0] wait_edges;
	logic issued;
	wire sel=target!=NONE && beat.command!=0;
	wire terminal=sel && issued && wait_edges==0;
	wire frozen=job_live || cs==2 || dispatch_rev.failed;
	wire legal_lane=lanes==15 || lanes==3 || lanes==12 || lanes==1 || lanes==2 || lanes==4 || lanes==8;
	wire word_access=a[1:0]==0 && legal_lane;
	wire palette_busy=wr && target==PAL && palette_bus_rev.busy;
	// Keep retired windows decoded so a request cannot spill into system RAM.
	wire [2:0] job_refusal;
	wire [2:0] preliminary=(a>=32'hf005e800 && a<32'hf005ed20) ? 3'd6 :
		target==RETIRED ? 3'd1 :
		!word_access || (!mem && lanes!=15) ? 3'd2 :
		beat.command==3 || (wr ? readonly : writeonly) ? 3'd1 :
		palette_busy ? 3'd4 :
		wr && badvalue ? 3'd3 :
		target==CTRL && |job_refusal ? job_refusal :
		wr && (target==EDIT || (target==CTRL && off=='h30c)) && frozen ? 3'd4 :
		wr && target==CTRL && off=='h30c && lost ? 3'd4 :
		target==FIFO && us!=1 ? 3'd7 : 3'd0;
	wire [2:0] reason=preliminary!=0 ? preliminary :
		wr && target==COP && mem && copper_bus_rev_locked ? 3'd6 : 3'd0;
	// A blocked MMIO beat cannot stop the display, retirement or FIFO drain.
	wire tick=timebase_fwd.guest_due && running;
	wire blank=tick && timebase_fwd.vblank && !picture_fwd.busy && !picture_fwd.fault;
	wire fifo_wait=target==FIFO && (level>=16 || !upload_rev.space || upload_rev.fault);
	wire edit_wait=target==EDIT && !editing_rev_ready;
	wire control_wait=target==CTRL && wr && bad_run;
	wire mmio_wait=control_wait || (preliminary==0 && (fifo_wait || edit_wait));
	wire ack=tick && terminal && !mmio_wait;
	wire accept=ack && reason==0;
	wire action=tick && terminal && target==CTRL && wr && preliminary==0 && !bad_run;
	wire rel=action && off=='h0b0;
	wire opening=action && off=='h348 && d==1;
	wire aborting=(rel || (action && off=='h348 && d==2)) && us==1;
	wire pushing=ack && target==FIFO && wr && preliminary==0;
	wire pop=level!=0 && phase;
	wire [4:0] after_level=level+{4'd0,pushing}-{4'd0,pop};
	// A push always leaves at least one word. Wait for DDR acceptance
	// in DRAINING even if the architectural FIFO has already emptied.
	wire drained=level==0 || (level==1 && phase);
	wire closing=(us==2 || aborting) && drained && upload_rev.empty && !upload_rev.fault;
	wire drop=rel || (tick && bad_run);
	wire lose=tick && fault_now;
	wire acknowledge=action && off=='h304 && d[2];
	// Reset the CP, PP, blitter, scratch RAMs and drain for one clock. Reset
	// scanout only when it faulted. An engine fault leaves the display running.
	always_ff @(posedge clk) begin
		engine_reset<=!reset && lose;
		scan_reset<=!reset && lose && picture_fwd.fault;
	end
	wire job_start=action && off=='h374 && d==1;
	wire job_stop=rel || (action && off=='h374 && d==0);
	wire submit=action && off=='h30c;
	wire preview=running && sel && preliminary==0 && (issued || timebase_fwd.guest_due);
	wire cop_req=preview && target==COP && (mem ? issued : terminal);
	assign guest_rev.ready=ack;
	assign guest_rev.error=ack && reason!=0;
	assign guest_rev.reason=reason;
	assign guest_rev.rdata=mask & (target==EDIT ? editing_rev_data : target==COP ? copper_bus_rev_data :
		target==COMP ? compose_bus_rev_data :
		target==PAL ? palette_bus_rev.data : rd);
	// RELEASE is a CTRL write, so idx is already zero. Only Copper's
	// control-select bit changes. The palette index stays local to decode.
	assign host_fwd.word_index={idx[14:13],idx[12] | rel,idx[11:0]};
	assign host_fwd.be=wr ? lanes : 4'd0;
	assign write_data_fwd.data=rel ? 0 : opening ? dest : d;
	assign editing_fwd.request=preview && target==EDIT;
	assign editing_fwd.commit_io=accept && target==EDIT;
	assign copper_bus_fwd_request=cop_req || rel;
	assign copper_bus_fwd_commit_io=(accept && target==COP) || rel;
	assign compose_bus_fwd.request=preview && target==COMP;
	assign compose_bus_fwd.commit_io=accept && target==COMP;
	// Palette RAM never waits for the upload FIFO or the edit port.
	// Qualify locally so neither can drive the RAM write enable.
	wire palette_ok=target==PAL && word_access && beat.command!=3 && !palette_busy;
	wire palette_commit=tick && terminal && palette_ok;
	assign palette_bus_fwd.request=running && sel && palette_ok && (issued || timebase_fwd.guest_due);
	assign palette_bus_fwd.commit_io=palette_commit;
	`ifndef SYNTHESIS
	always_ff @(posedge clk) if (!reset) begin
		assert(palette_bus_fwd.request==(preview && target==PAL));
		assert(palette_commit==(accept && target==PAL));
	end
	`endif
	assign blank_fwd.vblank=blank;
	assign timebase_rev.irq6=blank;
	assign timebase_rev.gfx_ready=running;
	always_ff @(posedge clk)
		if(reset) begin issued<=0; wait_edges<=0; end
		else if(tick) begin
			if(!sel || ack) issued<=0;
			else if(!issued) begin
				issued<=1;
				wait_edges<=!mem ? 0 : 1;
			end else if(wait_edges!=0) wait_edges<=wait_edges-1'b1;
		end

	// The CP reports slot 0 words 0, 1 and 5 as it starts each frame.
	// The running frame's pair is what a later publication shows.
	typedef struct packed {
		logic [23:0] r0,r1;
		logic valid,flip;
	} frame_t;
	frame_t active,waiting;
	logic [1:0] field_no;
	logic [31:0] saved_id;
	wire [31:0] ev=validation_fwd.data;
	wire frame_word=validation_fwd.event_kind==1 && !job_live && field_no!=3;
	always_ff @(posedge clk) begin
		if(reset) begin
			field_no<=0; active<='0;
		end else if(dispatch_fwd.permit) field_no<=0;
		else if(frame_word) begin
			field_no<=field_no+1'b1;
			case(field_no)
				0: active.r0<=ev[23:0];
				1: active.r1<=ev[23:0];
				default: begin
					active.valid<=ev[0];
					active.flip<=ev[4];
				end
			endcase
		end
	end
	// Update the inclusive end with either parameter write. OPEN checks
	// only alignment and the VRAM bound. Page locks belong to software.
	logic [32:0] uplast;
	wire [32:0] next_last={1'b0,d}+{1'b0,off[2] ? dest : length}-33'd1;
	always_ff @(posedge clk) begin
		if(reset) uplast<=0;
		else if(action && (off=='h340 || off=='h344)) uplast<=next_last;
	end
	wire [2:0] refusal=job_live || us!=0 || lost ? 1 :
		(|dest[1:0] || |length[1:0] || length==0 || |uplast[32:24]) ? 3 : 0;
	wire opened=opening && refusal==0;
	assign upload_fwd.open=opened;
	assign upload_fwd.push=pushing;
	always_ff @(posedge clk) begin
		if(reset) begin
			dest<=0; length<=0; remain<=0; us<=0; phase<=0; level<=0; result<=0; denied<=0;
		end else if(lose) begin
			// The drain is reset with the engines. Its words are lost.
			us<=0; phase<=0; level<=0;
		end else if(tick) begin
			if(action && off=='h340) dest<=d;
			if(action && off=='h344) length<=d;
			if(opening) begin
				result<=refusal;
				if(refusal!=0) denied<=denied+1'b1;
			end
			if(opened) begin remain<=length; us<=1; end
			if(pushing) remain<=remain-4;
			if(aborting || (pushing && remain==4)) us<=2;
			if(closing) us<=0;
			level<=after_level;
			phase<=level!=0 && !phase;
		end
	end

	// Retire into the one-entry presentation latch or bypass on the same blank.
	wire finish=tick && !job_live && dispatch_rev.complete && !bad_run && (!saved || blank);
	wire publish=blank && (saved || finish);
	wire keep_result=(saved && !publish) || (finish && (!publish || saved));
	wire free_engine=!run || finish;
	wire [1:0] control_now=rel ? 2'd1 : action && off=='h304 ? d[1:0] : ctl;
	wire queued=cs==2;
	wire replay=blank && !queued && have_active && !keep_result && !submit;
	wire eligible=tick && !job_live && !job_start && !dispatch_rev.failed && !lost && !fault_now &&
		!control_now[0] && free_engine && (queued || replay);
	wire launch=eligible;
	// A simultaneous finish and launch uses the live pair. The CP holds a
	// frame that draws a raster until the prior flip publishes.
	wire prior_flip=finish ? active.flip && active.valid : waiting.flip && waiting.valid;
	wire stall_issue=keep_result && SINGLE && prior_flip;
	wire toggles=saved ? waiting.flip & waiting.valid : active.flip & active.valid;
	wire after_front=publish ? front^toggles : front;
	`include "control_job.svh"
	// CP consumes a coherent command one graphics clock after acceptance.
	// The hold level also travels with a simultaneous permit and front swap.
	always_ff @(posedge clk) begin
		if(reset) dispatch_fwd<='0;
		else begin
			dispatch_fwd.commit<=submit || job_start;
			dispatch_fwd.job<=job_live || job_start;
			dispatch_fwd.cancel<=drop || (job_stop && job_live && !job_executing);
			dispatch_fwd.permit<=launch || job_launch;
			dispatch_fwd.replay<=launch && replay;
			dispatch_fwd.front<=after_front;
			dispatch_fwd.retire_ready<=finish || (tick && bad_run) || job_done;
			dispatch_fwd.issue_hold<=launch ? stall_issue : delay_issue && !publish;
		end
	end
	assign timebase_rev.irq9=launch;
	// Prototype: LOST entry also raises source 10, which the kernel enables.
	assign timebase_rev.irq10=publish || (lose && !lost);
	assign palette_bus_fwd.hold_load=saved;
	assign palette_bus_fwd.publish=publish;
	assign palette_bus_fwd.discard=rel || (tick && bad_run && !saved) || (lose && !publish);
	assign apply_fwd.apply=blank && (publish || !run);
	always_ff @(posedge clk) begin
		if(reset) begin
			frames<=0; serial<=0; active_id<=0; started<=0; published<=0; refusals<=0; shown_id<=0;
			ctl<=1; cs<=0; front<=0; have_active<=0; saved<=0; delay_issue<=0; verdict<=0;
			list_error<=0; lost<=0;
			waiting<='0; saved_id<=0;
		end else if(tick) begin
			ctl<=control_now;
			if(blank) frames<=frames+1'b1;
			if(submit) begin cs<=2; serial<=serial+1'b1; verdict<=0; end
			saved<=keep_result;
			if(publish) begin
				front<=after_front; published<=published+1'b1; shown_id<=saved ? saved_id : active_id;
				delay_issue<=0;
			end
			if(finish) begin
				waiting<=active; saved_id<=active_id;
			end
			if(launch) begin
				list_error<=0;
				started<=started+1'b1; delay_issue<=stall_issue;
				if(control_now[1]) ctl[0]<=1;
				if(queued) begin
					have_active<=1; active_id<=serial; cs<=0;
				end
			end
			// Stop replay and discard any younger pending commit. No flip or
			// publication for this list. FRAME_COMMIT identifies the failure.
			if(bad_run) begin
				ctl<=1; cs<=0; have_active<=0; delay_issue<=0;
				verdict<={6'd0,ev[25:0]}; refusals<=refusals+1'b1; list_error<=1;
			end
			if(rel) begin cs<=0; list_error<=0; end
			// Device LOST: the engines restart empty and keep no list, result
			// or upload. After an engine fault scanout keeps the shown raster.
			if(lose) begin
				cs<=0; have_active<=0; saved<=0; delay_issue<=0; lost<=1;
			end else if(acknowledge) lost<=0;
		end
	end

	wire valid_pair=saved ? waiting.valid : active.valid;
	wire [23:0] rbase=saved ? (after_front ? waiting.r1 : waiting.r0) :
							  (after_front ? active.r1 : active.r0);
	logic [23:0] shown_r;
	logic view_pending;
	wire [23:0] next_r=publish && valid_pair ? rbase : shown_r;
	// A scanout fault may come from the raster itself, so the restarted
	// scanout shows the reset raster at VRAM 0 until the next publication.
	always_ff @(posedge clk) begin
		view_pending<=!reset && blank;
		if(reset || (lose && picture_fwd.fault)) shown_r<=0;
		else if(blank) shown_r<=next_r;
	end
	assign view_fwd.valid=view_pending;
	assign view_fwd.data=shown_r;
	// Both raster pages are word aligned.
	// Either 32-bit half may straddle a word-aligned display boundary.
	wire [21:0] low = {protection_fwd.beat_index,1'b0};
	wire [21:0] high = {protection_fwd.beat_index,1'b1};
	wire low_hit = protection_fwd.halves[0] && (low-shown_r[23:2]) < 22'd196608;
	wire high_hit = protection_fwd.halves[1] && (high-shown_r[23:2]) < 22'd196608;
	// Defer grants on the blank edge until the new base has been registered.
	assign protection_rev.allow = !protection_fwd.check || !(|protection_fwd.halves) ||
		(!blank && (!(picture_fwd.busy || view_pending) || !(low_hit || high_hit)));
endmodule
