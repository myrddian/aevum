// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Only requests and completions cross this boundary. All device timing is local.
module cons32_csc #(parameter integer RAM_BITS=24, ROM_BITS=17) (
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
	output logic cpu_fault,
	output logic [2:0] cpu_reason,
	output logic cpu_irq,
	output logic cpu_snoop_valid,
	output logic [31:0] cpu_snoop_addr,
	output logic mem_req,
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
	typedef enum logic [3:0] {IDLE,DRAIN,ROUTE,SERVICE,MEMORY,NOTIFY,COMMIT,RETURN_CPU} state_t;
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
	wire [31:0] list_addr[2],list_data[2],list_q[2];
	wire [2:0] list_ref[2];
	wire [1:0] events;
	wire pick=list_cmd[turn]!=0 ? turn : !turn;
	wire list_reg=state==ROUTE && target==LIST && !bad && reject==0;
	wire active=cpu_run && !sup_quiesce && !guest_reset;
	wire drain=state!=IDLE;
	wire seq_done=state==COMMIT;
	genvar i;
	generate for (i=0;i<2;i++) begin : lists
		wire hit=list_reg && addr[7]==i;
		cons32_compact_seq sequencer (.clk(clk_c),.reset(guest_reset),
			.advance(active || drain),.complete(seq_done && owner==i+1),
			.bus_fault(cpu_fault || cpu_reason!=0),.event_irq(events[i]),
			.reg_read(hit && !store),.reg_write(hit && store),.regno(addr[6:2]),.reg_data(payload),
			.data_in(cpu_rdata),.command(list_cmd[i]),.address(list_addr[i]),.write_data(list_data[i]),
			.readback(list_q[i]),.refusal(list_ref[i]));
	end endgenerate
	assign sys_aux_events={gfx_aux_irq10,gfx_aux_irq9,|events,gfx_aux_irq6,snd_aux_irq5,disk_aux_irq3};
	assign disk_aux_advance=!guest_reset && (active || drain);
	assign sys_aux_advance=disk_aux_advance;
	always_ff @(posedge clk_c) cpu_irq<=!guest_reset && sys_aux_irq;

	// A single physical tag array covers both bus masters. BOOT bypasses the cache.
	(* ramstyle="M10K, no_rw_check" *) logic [43:0] words[0:2047];
	logic [43:0] lookup;
	logic [11:0] sweep;
	logic seen_graphics;
	wire clearing=!sweep[11];
	wire hit_ram=lookup[43:32]=={1'b1,addr[23:13]};
	// In IDLE the CPU bus already holds a registered request. Only main
	// RAM can start at acceptance. A continuation still uses ROUTE.
	wire cpu_accept=active && cpu_grant && cpu_cmd!=0;
	wire fast_ram=state==IDLE && cpu_accept && cpu_cmd!=3 &&
		(cpu_addr >> RAM_BITS)==0 && cpu_addr[1:0]==0 && cpu_lanes!=0;
	wire fast_hit=cpu_cmd==1 && lookup[43:32]=={1'b1,cpu_addr[23:13]};
	wire [31:0] cpu_mask={{8{cpu_lanes[3]}},{8{cpu_lanes[2]}},{8{cpu_lanes[1]}},{8{cpu_lanes[0]}}};
	wire takeover=sup_quiesce && state==IDLE;
	wire booting=takeover && boot_req;
	wire boot_bad=boot_addr[1:0]!=0 || boot_lanes==0 ||
		(boot_rom_upload ? boot_addr[31:17]!=15'h7fff : (boot_addr >> RAM_BITS)!=0);
	// ROUTE uses the saved address for lists and sequential reads.
	wire [10:0] index=state==ROUTE ? addr[12:2] : cpu_addr[12:2];
	always_ff @(negedge clk_c) lookup<=words[index];
	wire cache_write=fast_ram ? !fast_hit : state==MEMORY && target==RAM;
	always_ff @(posedge clk_c) begin
		if (cold || guest_reset || booting) sweep<=0;
		else if (clearing) begin
			words[sweep[10:0]]<=0;
			sweep<=sweep+1'b1;
		end else if (cache_write && mem_done && !mem_fault)
			words[mem_addr[12:2]]<={&mem_lanes,mem_addr[23:13],mem_write ? mem_wdata : mem_rdata};
		if (cold || guest_reset) seen_graphics<=0;
		else if (gfx_aux_initialized) seen_graphics<=1;
	end
	assign sup_start_ready=seen_graphics && mem_initialized && !clearing && !boot_req && !guest_reset;
	assign sup_quiesced=takeover;
	assign mem_req=booting ? !boot_bad : (state==MEMORY || (fast_ram && !fast_hit));
	assign mem_write=booting || (state==IDLE ? cpu_cmd==2 : store);
	assign mem_lanes=booting ? boot_lanes : !mem_write ? 4'hf : state==IDLE ? cpu_lanes : be;
	assign mem_addr=booting ? boot_addr : state==IDLE ? cpu_addr : addr;
	assign mem_wdata=booting ? boot_wdata : state==IDLE ? cpu_wdata : payload;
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
	// A list changes its offer only on a list register write or COMMIT.
	// Neither coincides with a RAM hit. Sample priority with the hit so
	// live sequencer state never drives grant, MEM or loader completion.
	wire stream_credit=state==RETURN_CPU && offer_next;
	assign cpu_grant=(state==IDLE || stream_credit) && !sup_quiesce && !guest_reset && !cold && !clearing;
	assign cpu_done=state==RETURN_CPU;
	assign cpu_snoop_valid=state==NOTIFY;
	assign cpu_snoop_addr=addr;

	// A quiet edge revokes issue credit before DMA captures its payload.
	// A CPU transaction launched on the preceding edge still wins.
	always_ff @(posedge clk_c) begin
		select<=0;
		offer_next<=0;
		if (cold || guest_reset) begin
			state<=IDLE;
			turn<=0;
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
						cpu_rdata<=mem_fault || cpu_cmd==2 ? 0 : mem_rdata & cpu_mask;
						cpu_fault<=mem_fault;
						cpu_reason<=0;
						state<=RETURN_CPU;
					end else state<=MEMORY;
				end else if (active && list_pending && !clearing) state<=DRAIN;
			end
			DRAIN: if (!active || cpu_cmd!=0 || list_cmd[pick]==0) state<=IDLE;
			else begin
				owner<=pick ? 2 : 1;
				cmd<=list_cmd[pick];
				addr<=list_addr[pick];
				payload<=list_data[pick];
				be<=15;
				turn<=!pick;
				state<=ROUTE;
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
					FEATURES: finish(8,0,0);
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
				end else finish(mem_rdata & mask,mem_fault,0);
			end
			NOTIFY: if (cpu_snoop_ready) state<=COMMIT;
			default: state<=IDLE;
		endcase
	end
endmodule
