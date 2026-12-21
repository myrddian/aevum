// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Only requests and completions cross this boundary. All device timing is local.
module cons32_csc #(parameter integer RAM_BITS=24, ROM_BITS=17, parameter bit BURSTS=0) (
	input wire clk_c, cold, guest_reset,
	input wire [1:0] cpu_cmd,
	input wire [31:0] cpu_addr,
	input wire [3:0] cpu_lanes,
	input wire [31:0] cpu_wdata,
	input wire cpu_snoop_ready,
	input wire cpu_run,
	output logic cpu_grant,
	output logic cpu_done,
	output logic [31:0] cpu_rdata,
	output logic [95:0] cpu_extra_rdata,
	output logic [3:0] cpu_line_mask,
	output logic cpu_fault,
	output logic [2:0] cpu_reason,
	output logic cpu_irq,
	output wire cpu_probe, cpu_probe_clean, cpu_snoop_line,
	input wire [3:0] cpu_probe_mask,
	input wire [127:0] cpu_probe_data,
	input wire [RAM_BITS-12:0] cpu_probe_tag,
	input wire cpu_probe_dirty, cpu_dirty,
	output logic cpu_snoop_valid,
	output logic [31:0] cpu_snoop_addr,
	output logic mem_req, mem_burst,
	output wire [95:0] mem_extra_wdata,
	input wire [95:0] mem_extra_rdata,
	output logic mem_write,
	output logic [31:0] mem_addr,
	output logic [3:0] mem_lanes,
	output logic [31:0] mem_wdata,
	output logic mem_rom_upload,
	input wire mem_done,
	input wire mem_fault,
	input wire [31:0] mem_rdata,
	input wire mem_initialized,
	output logic [15:0] mmio_addr,
	output logic [31:0] mmio_wdata,
	output logic [3:0] mmio_lanes,
	output logic mmio_write,
	output logic slot0_sel,
	input wire [31:0] slot0_rdata,
	input wire [1:0] slot0_status,
	output logic slot1_sel,
	input wire [31:0] slot1_rdata,
	input wire [1:0] slot1_status,
	output logic slot2_sel,
	input wire [31:0] slot2_rdata,
	input wire [1:0] slot2_status,
	output logic slot3_sel,
	input wire [31:0] slot3_rdata,
	input wire [1:0] slot3_status,
	input wire gfx_aux_irq6,
	input wire gfx_aux_irq9,
	input wire gfx_aux_irq10,
	input wire gfx_aux_initialized,
	input wire snd_aux_irq5,
	output logic disk_aux_advance,
	input wire disk_aux_irq3,
	output logic sys_aux_advance,
	output logic [5:0] sys_aux_events,
	input wire sys_aux_irq,
	input wire boot_req,
	input wire boot_rom_upload,
	input wire [31:0] boot_addr,
	input wire [3:0] boot_lanes,
	input wire [31:0] boot_wdata,
	output logic boot_done,
	output logic boot_fault,
	input wire sup_quiesce,
	output logic sup_quiesced,
	output logic sup_start_ready
);
	localparam [3:0] RAM=4, ROM=5, LIST=6, SIZE=7, FEATURES=8;
	typedef enum logic [3:0] {IDLE,DRAIN,ROUTE,SERVICE,MEMORY,NOTIFY,COMMIT,RETURN_CPU,
		COPY_READ,COPY_WAIT,COPY_WRITE,COPY_NOTIFY,COPY_ERROR,COPY_NEXT,CLEAN} state_t;
	state_t state;
	logic [31:0] addr, payload;
	logic [3:0] be;
	logic [1:0] cmd, owner;
	logic turn;
	(* preserve *) logic offer_next;
	wire from_list=owner!=0;
	wire store=cmd==2;
	wire [3:0] target;
	wire [15:0] local_word;
	wire [2:0] reject;
	wire bad=addr[1:0]!=0 || be==0 || cmd==3;
	cons32_csc_decode #(.RAM_BITS(RAM_BITS),.ROM_BITS(ROM_BITS)) decoder (
		.a(addr),.lanes(be),.write(store),.from_list,.malformed(cmd==3),
		.target,.word(local_word),.reason(reject));
	wire [31:0] mask={{8{be[3]}},{8{be[2]}},{8{be[1]}},{8{be[0]}}};

	wire [1:0] list_cmd[2];
	wire list_burst[2];
	// One 16-byte buffer here, one in the ordered MEM port. Once a
	// write posts, the port drains it while we arbitrate the next line.
	logic [127:0] copy_data;
	logic [31:0] copy_addr, copy_dst;
	logic deferred, hit_reply;
	wire copy_read=state==COPY_READ || state==COPY_WAIT;
	wire copy_write=state==COPY_WRITE;
	wire copy_mem=copy_read || copy_write;
	wire copy_failed=state==COPY_ERROR;
	wire copy_done=copy_failed || (state==COPY_NOTIFY && cpu_snoop_ready);
	assign mem_extra_wdata=copy_data[127:32];
	wire [31:0] list_addr[2],list_data[2],list_q[2];
	wire [2:0] list_ref[2];
	wire [1:0] events;
	wire pick=list_cmd[turn]!=0 ? turn : !turn;
	wire list_reg=state==ROUTE && target==LIST && !bad && reject==0;
	wire active=cpu_run && !sup_quiesce && !guest_reset;
	wire drain=state!=IDLE;
	wire seq_done=state==COMMIT || copy_done;
	wire list_grant=active && list_cmd[pick]!=0 &&
		((state==DRAIN && cpu_cmd==0) || (state==COPY_NEXT && cpu_cmd!=2 && list_burst[pick]));
	genvar i;
	generate for (i=0;i<2;i++) begin : lists
		wire hit=list_reg && addr[7]==i;
		cons32_compact_seq #(.BURST_BITS(BURSTS ? RAM_BITS : 0)) sequencer (
			.burst(list_burst[i]),.clk(clk_c),.reset(guest_reset),
			.advance(active || drain),.complete(seq_done && owner==i+1),
			.bus_fault(copy_failed || cpu_fault || cpu_reason!=0),.event_irq(events[i]),
			.reg_read(hit && !store),.reg_write(hit && store),.regno(addr[6:2]),.reg_data(payload),
			.data_in(copy_failed ? copy_addr : cpu_rdata),.command(list_cmd[i]),.address(list_addr[i]),.write_data(list_data[i]),
			.readback(list_q[i]),.refusal(list_ref[i]));
	end endgenerate
	assign sys_aux_events={gfx_aux_irq10,gfx_aux_irq9,|events,gfx_aux_irq6,snd_aux_irq5,disk_aux_irq3};
	assign disk_aux_advance=!guest_reset && (active || drain);
	assign sys_aux_advance=disk_aux_advance;
	always_ff @(posedge clk_c) cpu_irq<=!guest_reset && sys_aux_irq;

	// CPU and lists share the same physical tags. BOOT bypasses the cache.
	localparam integer WORD_BITS=32+1+(RAM_BITS-13);
	logic [WORD_BITS-1:0] lookup;
	logic [11:0] sweep;
	logic seen_graphics;
	wire clearing=!sweep[11];
	wire hit_ram=lookup[WORD_BITS-1:32]=={1'b1,addr[RAM_BITS-1:13]};
	// In IDLE the CPU bus already holds a registered request. Only main
	// RAM can start at acceptance. A continuation still uses ROUTE.
	wire cpu_accept=active && cpu_grant && cpu_cmd!=0;
	wire cpu_ram=cpu_cmd!=3 &&
		(cpu_addr >> RAM_BITS)==0 && cpu_addr[1:0]==0 && cpu_lanes!=0;
	wire fast_ram=state==IDLE && cpu_accept && cpu_ram;
	wire fast_hit=cpu_cmd==1 && lookup[WORD_BITS-1:32]=={1'b1,cpu_addr[RAM_BITS-1:13]};
	wire [31:0] cpu_mask={{8{cpu_lanes[3]}},{8{cpu_lanes[2]}},{8{cpu_lanes[1]}},{8{cpu_lanes[0]}}};
	// Return dirty guest RAM before the supervisor can reset or upload.
	logic [8:0] clean_index;
	wire cleaning=state==CLEAN;
	// The final dirty store or DMA acknowledgement must finish first.
	// The counter and list state never feed BOOT or reset combinationally.
	logic boot_grant;
	always_ff @(posedge clk_c) begin
		if (cold) boot_grant<=1;
		else boot_grant<=sup_quiesce && state==IDLE && !cpu_dirty;
	end
	wire takeover=sup_quiesce && boot_grant;
	wire booting=takeover && boot_req;
	// Four word banks permit one line fill without a read-modify-write.
	// Independent tags keep direct-mapped partial writes conservative.
	wire [127:0] fill_line={mem_extra_rdata,mem_rdata};
	wire [127:0] write_line={mem_extra_wdata,mem_wdata};
	wire [31:0] clean_addr={{(32-RAM_BITS){1'b0}},cpu_probe_tag,clean_index,2'b0};
	wire [31:0] request_addr=cleaning ? clean_addr : copy_mem ? copy_addr : booting ? boot_addr :
		state==IDLE ? cpu_addr : addr;
	wire [31:0] read_word=mem_burst ? fill_line[request_addr[3:2]*32+:32] : mem_rdata;
	wire boot_bad=boot_addr[1:0]!=0 || boot_lanes==0 ||
		(boot_rom_upload ? boot_addr[31:17]!=15'h7fff : (boot_addr >> RAM_BITS)!=0);
	// ROUTE uses the saved address for lists and sequential reads.
	wire [10:0] index=state==ROUTE ? addr[12:2] : cpu_addr[12:2];
	logic [1:0] read_bank;
	always_ff @(negedge clk_c) read_bank<=index[1:0];
	wire [WORD_BITS-1:0] bank_data[4];
	always_comb lookup=bank_data[read_bank];
	wire cache_write=cleaning || copy_write || (fast_ram ? !fast_hit : state==MEMORY && target==RAM);
	always_ff @(posedge clk_c) begin
		if (cold || guest_reset || booting) sweep<=0;
		else if (clearing) sweep<=sweep+1'b1;
		if (cold || guest_reset) seen_graphics<=0;
		else if (gfx_aux_initialized) seen_graphics<=1;
	end
	genvar k;
	generate for (k=0;k<4;k++) begin : cache_bank
		wire update=cache_write && mem_done && !mem_fault && (mem_burst || mem_addr[3:2]==k);
		wire [31:0] filled=mem_burst ? (mem_write ? write_line[32*k+:32] : fill_line[32*k+:32]) :
			(mem_write ? mem_wdata : mem_rdata);
		cons32_cache_bank #(.WIDTH(WORD_BITS),.BITS(9)) storage (
			.clk(clk_c),.write(clearing || update),.dest(clearing ? sweep[8:0] : mem_addr[12:4]),
			.data(clearing ? {WORD_BITS{1'b0}} : {&mem_lanes,mem_addr[RAM_BITS-1:13],filled}),
			.lookup(index[10:2]),.q(bank_data[k]));
	end endgenerate
	assign sup_start_ready=seen_graphics && mem_initialized && !clearing && !boot_req && !guest_reset;
	assign sup_quiesced=takeover;
	assign mem_req=cleaning ? cpu_probe_dirty : booting ? !boot_bad :
		(copy_mem || state==MEMORY || (fast_ram && !fast_hit));
	assign mem_write=cleaning ? 1'b1 : copy_mem ? copy_write : booting || (state==IDLE ? cpu_cmd==2 : store);
	assign mem_lanes=cleaning || copy_mem ? 4'hf : booting ? boot_lanes : !mem_write ? 4'hf : state==IDLE ? cpu_lanes : be;
	assign mem_burst=BURSTS && !booting && (copy_mem || (fast_ram ? cpu_cmd==1 :
		state==MEMORY && target==RAM && !store));
	assign mem_addr=mem_burst ? {request_addr[31:4],4'b0} : request_addr;
	assign mem_wdata=cleaning ? cpu_probe_data[32*clean_index[1:0]+:32] : copy_write ? copy_data[31:0] :
		booting ? boot_wdata : state==IDLE ? cpu_wdata : payload;
	assign mem_rom_upload=booting && boot_rom_upload;
	assign boot_done=booting && (boot_bad || mem_done);
	assign boot_fault=boot_done && (boot_bad || mem_fault);

	logic [3:0] select;
	assign {slot3_sel,slot2_sel,slot1_sel,slot0_sel}=select;
	wire [1:0] statuses[4];
	wire [31:0] replies[4];
	assign statuses[0]=slot0_status;
	assign replies[0]=slot0_rdata;
	assign statuses[1]=slot1_status;
	assign replies[1]=slot1_rdata;
	assign statuses[2]=slot2_status;
	assign replies[2]=slot2_rdata;
	assign statuses[3]=slot3_status;
	assign replies[3]=slot3_rdata;
	logic [1:0] slot;
	wire [1:0] status=statuses[slot];
	wire [31:0] reply=replies[slot];
	task automatic finish(input logic [31:0] value, input logic error, input logic [2:0] refusal);
		begin
			cpu_rdata<=error || store ? 0 : refusal!=0 ? mask : value;
			cpu_fault<=error;
			cpu_reason<=error ? 0 : refusal;
			state<=from_list ? COMMIT : RETURN_CPU;
		end
	endtask
	wire list_pending=list_cmd[0]!=0 || list_cmd[1]!=0;
	// A list changes its offer only on a list register write or completion.
	// Sample priority with an ordinary CPU hit so
	// live sequencer state never drives grant, MEM or loader completion.
	wire stream_credit=state==RETURN_CPU && offer_next;
	assign cpu_grant=(state==IDLE || stream_credit || state==COPY_READ) &&
		!sup_quiesce && !guest_reset && !cold && !clearing;
	assign cpu_done=state==RETURN_CPU || hit_reply;
	assign cpu_snoop_valid=state==NOTIFY || state==COPY_NOTIFY;
	// The quiet arbitration edge doubles as a read probe. Only matching
	// dirty words override the shared cache or a burst from SDRAM.
	wire [31:0] probe_addr=list_addr[pick];
	wire [1:0] probe_lane=probe_addr[3:2];
	logic [3:0] copy_mask;
	assign cpu_probe=state==DRAIN || state==COPY_NEXT || cleaning;
	assign cpu_probe_clean=cleaning && mem_done && cpu_probe_dirty && !mem_fault;
	// Reserve the destination at the concurrent CPU credit. A victim
	// write must not queue behind a DMA write to the same word.
	assign cpu_snoop_line=state==COPY_READ || state==COPY_NOTIFY;
	assign cpu_snoop_addr=cleaning ? {21'd0,clean_index,2'b0} :
		cpu_probe ? probe_addr : cpu_snoop_line ? copy_dst : addr;

	// Return the other three words on the same edge as cpu_rdata.
	// The requested word remains on the scalar port. Its slot in the
	// extension carries word zero. CSC banks can contain unrelated tags.
	wire [127:0] cached_line;
	wire [3:0] cached_mask;
	wire [31:0] lookup_addr=state==ROUTE ? addr : cpu_addr;
	generate for (i=0;i<4;i++) begin : reply_bank
		assign cached_line[32*i+:32]=bank_data[i][31:0];
		assign cached_mask[i]=bank_data[i][WORD_BITS-1:32]=={1'b1,lookup_addr[RAM_BITS-1:13]};
	end endgenerate
	task automatic return_line(input logic [127:0] data, input logic [3:0] lanes,
		input logic [1:0] lane);
		cpu_line_mask<=lanes;
		for (int i=1;i<4;i++) cpu_extra_rdata[32*(i-1)+:32]<=
			i==lane ? data[31:0] : data[32*i+:32];
	endtask

	// A quiet edge revokes issue credit before DMA captures its payload.
	// A CPU transaction launched on the preceding edge still wins.
	always_ff @(posedge clk_c) begin
		select<=0;
		cpu_line_mask<=0;
		if (BURSTS && ((fast_ram || (state==COPY_READ && cpu_accept && cpu_ram)) && fast_hit ||
			(state==ROUTE && !from_list && !store && target==RAM && hit_ram)))
			return_line(cached_line,cached_mask,lookup_addr[3:2]);
		else if (mem_burst && !copy_mem && !mem_write && mem_done && !mem_fault &&
			(fast_ram || (state==MEMORY && !from_list)))
			return_line(fill_line,4'hf,request_addr[3:2]);
		offer_next<=0;
		hit_reply<=0;
		if (cold || guest_reset) begin
			state<=IDLE;
			turn<=0;
			deferred<=0;
			owner<=0;
			cpu_fault<=0;
			cpu_reason<=0;
		end else case (state)
			IDLE, RETURN_CPU: begin
				// Retire a reply and accept one sequential RAM read together.
				// Reserve the next turn for a list already waiting at return.
				state<=IDLE;
				if (cpu_accept) begin
					owner<=0;
					cmd<=cpu_cmd;
					addr<=cpu_addr;
					payload<=cpu_wdata;
					be<=cpu_lanes;
					if (!fast_ram) state<=ROUTE;
					else if (fast_hit) begin
						cpu_rdata<=lookup[31:0] & cpu_mask;
						cpu_fault<=0;
						cpu_reason<=0;
						offer_next<=!list_pending && (&cpu_lanes) && !(&cpu_addr[RAM_BITS-1:2]);
						state<=RETURN_CPU;
					end else if (mem_done) begin
						cpu_rdata<=mem_fault || cpu_cmd==2 ? 0 : read_word & cpu_mask;
						cpu_fault<=mem_fault;
						cpu_reason<=0;
						state<=RETURN_CPU;
					end else state<=MEMORY;
				end else if (sup_quiesce && cpu_dirty) begin
					clean_index<=0;
					state<=CLEAN;
				end else if (active && list_pending && !clearing) state<=DRAIN;
			end
			CLEAN: begin
				if (!cpu_dirty) state<=IDLE;
				else if (!cpu_probe_dirty || cpu_probe_clean) clean_index<=clean_index+1'b1;
			end
			// The next aligned line has its own CPU credit. A waiting
			// CPU request may be taken on that read, even if it arrived
			// while the preceding write was draining. For a scalar
			// operation restore the normal idle offer and quiet edge.
			DRAIN,COPY_NEXT: if (!list_grant) state<=IDLE;
			else begin
				owner<=pick ? 2 : 1;
				cmd<=list_cmd[pick];
				addr<=list_addr[pick];
				payload<=list_data[pick];
				be<=15;
				turn<=!pick;
				if (list_burst[pick]) begin
					copy_mask<=cpu_probe_mask;
					copy_data<=cpu_probe_data;
					copy_addr<=list_addr[pick];
					copy_dst<=list_data[pick];
					deferred<=0;
					cpu_fault<=0;
					cpu_reason<=0;
					state<=COPY_READ;
				end else if (list_cmd[pick]==1 && cpu_probe_mask[probe_lane]) begin
					cpu_rdata<=cpu_probe_data[32*probe_lane+:32];
					cpu_fault<=0;
					cpu_reason<=0;
					state<=COMMIT;
				end else state<=ROUTE;
			end
			COPY_READ,COPY_WAIT: begin
				// One CPU credit during the source read. A cache hit can
				// retire before the store. Serialize everything else after
				// the snoop, using the ordinary CPU request registers.
				if (cpu_accept) begin
					state<=COPY_WAIT;
					if (cpu_ram && fast_hit) begin
						cpu_rdata<=lookup[31:0] & cpu_mask;
						hit_reply<=1;
					end else begin
						deferred<=1;
						cmd<=cpu_cmd;
						addr<=cpu_addr;
						payload<=cpu_wdata;
						be<=cpu_lanes;
					end
				end
				if (mem_done) begin
					if (mem_fault) state<=COPY_ERROR;
					else begin
						for (int j=0;j<4;j++)
							if (!copy_mask[j]) copy_data[32*j+:32]<=fill_line[32*j+:32];
						copy_addr<=copy_dst;
						state<=COPY_WRITE;
					end
				end
			end
			COPY_WRITE: if (mem_done) state<=mem_fault ? COPY_ERROR : COPY_NOTIFY;
			COPY_NOTIFY,COPY_ERROR: if (copy_done) begin
				owner<=0;
				state<=deferred ? ROUTE : (active && !copy_failed) ? COPY_NEXT : IDLE;
			end
			ROUTE: begin
				if (bad || reject!=0) finish(0,bad,reject);
				else case (target)
					RAM: if (!store && hit_ram) begin
						offer_next<=!list_pending && !from_list && (&be) && !(&addr[RAM_BITS-1:2]);
						finish(lookup[31:0] & mask,0,0);
					end else state<=MEMORY;
					ROM: state<=MEMORY;
					LIST: finish(list_q[addr[7]],0,list_ref[addr[7]]);
					SIZE: finish(32'd1<<RAM_BITS,0,0);
					FEATURES: finish(24,0,0);
					0,1,2,3: begin
						slot<=target[1:0];
						select<=4'b0001<<target[1:0];
						mmio_addr<=local_word;
						mmio_lanes<=be;
						mmio_wdata<=payload;
						mmio_write<=store;
						state<=SERVICE;
					end
					default: finish(0,1,0);
				endcase
			end
			SERVICE: if (status!=0) finish(reply,status==3,status==2 ? reply[2:0] : 3'd0);
			MEMORY: if (mem_done) begin
				if (from_list && store && !mem_fault) begin
					cpu_rdata<=payload;
					cpu_fault<=0;
					cpu_reason<=0;
					state<=NOTIFY;
				end else finish(read_word & mask,mem_fault,0);
			end
			NOTIFY: if (cpu_snoop_ready) state<=COMMIT;
			default: state<=IDLE;
		endcase
	end
endmodule
