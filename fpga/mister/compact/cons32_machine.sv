// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_machine #(parameter integer RAM_BITS = 24, SOUND_BITS = 18, ROM_BITS = 17) (
	input logic gfx_clk,
	input wire video_clk,
	output wire hs,vs,de,
	output wire [23:0] rgb,
	output v2_review_pkg::ddram_fwd_t ddram_fwd,
	input v2_review_pkg::ddram_rev_t ddram_rev,
	output v2_review_pkg::scaler_fwd_t scaler_fwd,
	input v2_review_pkg::scaler_rev_t scaler_rev,
	input logic clk_mem, clk_pin, cold, warm, download, native_dl, rom_dl, wr,
	output wire file_wait,
	input logic [26:0] file_address,
	input logic [15:0] file_data,
	input logic input_push, readonly_image, buffer_wr,
	input logic [9:0] mount, ack,
	input logic [31:0] event_word,
	input logic [63:0] image_bytes,
	input logic [7:0] buffer_addr,
	input logic [15:0] buffer_data,
	output wire [31:0] sd_lba,
	output wire [9:0] sd_rd, sd_wr,
	output wire [15:0] buffer_q,
	input wire cpu_clk,
	output wire initialized, loaded,
	output wire [2:0] phase,
	output wire signed [15:0] audio_left, audio_right,
	output wire SDRAM_CLK, SDRAM_nRAS, SDRAM_nCAS, SDRAM_nWE, SDRAM_nCS,
	output wire [12:0] SDRAM_A,
	output wire [1:0] SDRAM_BA,
	inout wire [15:0] SDRAM_DQ
);

	wire clk_c=cpu_clk, clk_g=gfx_clk, clk_m=clk_mem;
	wire [1:0] cpu_cmd;
	wire [31:0] cpu_addr;
	wire [3:0] cpu_lanes;
	wire [31:0] cpu_wdata;
	wire cpu_snoop_ready;
	wire cpu_probe,cpu_probe_clean,cpu_snoop_line,cpu_probe_dirty,cpu_dirty;
	wire [3:0] cpu_probe_mask;
	wire [127:0] cpu_probe_data;
	wire [RAM_BITS-12:0] cpu_probe_tag;
	wire cpu_run;
	wire cpu_grant;
	wire cpu_done;
	wire [31:0] cpu_rdata;
	wire [95:0] cpu_extra_rdata;
	wire [3:0] cpu_line_mask;
	wire cpu_fault;
	wire [2:0] cpu_reason;
	wire cpu_irq;
	wire cpu_snoop_valid;
	wire [31:0] cpu_snoop_addr;
	wire mem_req, mem_burst;
	wire [95:0] mem_extra_wdata, mem_extra_rdata;
	wire mem_write;
	wire [31:0] mem_addr;
	wire [3:0] mem_lanes;
	wire [31:0] mem_wdata;
	wire mem_rom_upload;
	wire mem_done;
	wire mem_fault;
	wire [31:0] mem_rdata;
	wire mem_initialized;
	wire [15:0] mmio_addr;
	wire [31:0] mmio_wdata;
	wire [3:0] mmio_lanes;
	wire mmio_write;
	wire slot0_sel;
	wire [31:0] slot0_rdata;
	wire [1:0] slot0_status;
	wire slot1_sel;
	wire [31:0] slot1_rdata;
	wire [1:0] slot1_status;
	wire slot2_sel;
	wire [31:0] slot2_rdata;
	wire [1:0] slot2_status;
	wire slot3_sel;
	wire [31:0] slot3_rdata;
	wire [1:0] slot3_status;
	wire gfx_aux_irq6;
	wire gfx_aux_irq9;
	wire gfx_aux_irq10;
	wire gfx_aux_initialized;
	wire snd_aux_irq5;
	wire disk_aux_advance;
	wire disk_aux_irq3;
	wire sys_aux_advance;
	wire [63:0] edge_time;
	wire [5:0] sys_aux_events;
	wire sys_aux_irq;
	wire pcm_valid;
	wire pcm_write;
	wire [15:0] pcm_word;
	wire [31:0] pcm_wdata;
	wire pcm_accept;
	wire pcm_reply;
	wire [31:0] pcm_rdata;
	wire boot_req;
	wire boot_rom_upload;
	wire [31:0] boot_addr;
	wire [3:0] boot_lanes;
	wire [31:0] boot_wdata;
	wire boot_done;
	wire boot_fault;
	wire sup_quiesce;
	wire sup_quiesced;
	wire sup_start_ready;
	wire native_stall, native_hold, native_req, rom_stall, rom_hold, rom_req;
	wire [31:0] native_addr, native_data, rom_addr, rom_data;
	wire [3:0] native_lanes, rom_lanes;
	wire programming=native_hold || rom_hold;
	wire upload=native_dl || rom_dl || download;
	logic [1:0] loader_reset='1;
	always_ff @(posedge clk_c or posedge cold)
		if (cold) loader_reset<='1;
		else loader_reset<={loader_reset[0],1'b0};
	logic parked, warm_pending, boot_error;
	wire request_stop=warm || warm_pending || upload || programming || !loaded || !initialized || boot_error;
	// One registered admission decision for the CPU and the fabric.
	// Finish the last accepted transaction before applying a guest reset.
	assign sup_quiesce=parked;
	wire boot_hold=parked;
	logic reset_hold;
	wire guest_reset=cold || reset_hold;
	wire reset=guest_reset;
	logic allow_file;
	always_ff @(posedge clk_c) begin
		reset_hold<=cold || (sup_quiesced && request_stop);
		allow_file<=!cold && sup_quiesced && initialized && request_stop;
	end
	assign file_wait=(upload && !allow_file) || native_stall || rom_stall;
	always_ff @(posedge clk_c) begin
		if (cold) begin
			parked<=1;
			warm_pending<=0;
			boot_error<=0;
		end else begin
			if (warm) warm_pending<=1;
			else if (sup_quiesced) warm_pending<=0;
			if (boot_fault) boot_error<=1;
			else if (upload && !programming) boot_error<=0;
			if (request_stop) parked<=1;
			else if (sup_start_ready) parked<=0;
		end
	end
	wire control_we,dispatch_we,program_accepted;
	wire [63:0] program_data;
	wire [11:0] program_addr;
	cons32_download #(.IMAGE_VERSION(4)) loader (.clk(clk_c),.reset(loader_reset[1]),.download(download && allow_file),
		.wr(wr && allow_file),.address(file_address),.data(file_data),.accepted(program_accepted),.loaded,
		.control_we,.dispatch_we,.program_addr,.program_data);
	cons32_native_loader #(.RAM_BITS(RAM_BITS),.IMAGE_VERSION(7)) native_file (
		.clk(clk_c),.cold(loader_reset[1]),.initialized,.download(native_dl && allow_file),.wr(wr && allow_file),
		.ready(boot_done && !rom_req),.file_address,.file_data,.stall(native_stall),
		.hold_cpu(native_hold),.request(native_req),.address(native_addr),.data(native_data),.lanes(native_lanes));
	cons32_native_loader #(.RAM_BITS(ROM_BITS),.ROM(1)) rom_file (
		.clk(clk_c),.cold(loader_reset[1]),.initialized,.download(rom_dl && allow_file),.wr(wr && allow_file),
		.ready(boot_done),.file_address,.file_data,.stall(rom_stall),
		.hold_cpu(rom_hold),.request(rom_req),.address(rom_addr),.data(rom_data),.lanes(rom_lanes));
	assign boot_addr=rom_req ? 32'hfffe0000 | rom_addr : native_addr;
	assign boot_lanes=rom_req ? rom_lanes : native_lanes;
	assign boot_wdata=rom_req ? rom_data : native_data;
	assign boot_req=rom_req || native_req;
	assign boot_rom_upload=rom_req;

	cons32_csc_cpu #(.RAM_BITS(RAM_BITS)) soc (.clk_c,.guest_reset,.boot_hold,.phase,.edge_time,
		.control_we,.dispatch_we,.program_addr,.program_data,.program_accepted,
		.cpu_cmd,
		.cpu_addr,
		.cpu_lanes,
		.cpu_wdata,
		.cpu_probe,.cpu_probe_clean,.cpu_snoop_line,.cpu_probe_mask,
		.cpu_probe_data,.cpu_probe_tag,.cpu_probe_dirty,.cpu_dirty,
		.cpu_snoop_ready,
		.cpu_run,
		.cpu_grant,
		.cpu_done,
		.cpu_rdata,.cpu_extra_rdata,.cpu_line_mask,
		.cpu_fault,
		.cpu_reason,
		.cpu_irq,
		.cpu_snoop_valid,
		.cpu_snoop_addr);
	cons32_csc #(.BURSTS(1),.RAM_BITS(RAM_BITS),.ROM_BITS(ROM_BITS)) csc (.clk_c,.cold,.guest_reset,
		.cpu_cmd,
		.cpu_addr,
		.cpu_lanes,
		.cpu_wdata,
		.cpu_probe,.cpu_probe_clean,.cpu_snoop_line,.cpu_probe_mask,
		.cpu_probe_data,.cpu_probe_tag,.cpu_probe_dirty,.cpu_dirty,
		.cpu_snoop_ready,
		.cpu_run,
		.cpu_grant,
		.cpu_done,
		.cpu_rdata,.cpu_extra_rdata,.cpu_line_mask,
		.cpu_fault,
		.cpu_reason,
		.cpu_irq,
		.cpu_snoop_valid,
		.cpu_snoop_addr,
		.mem_req,.mem_burst,.mem_extra_wdata,.mem_extra_rdata,
		.mem_write,
		.mem_addr,
		.mem_lanes,
		.mem_wdata,
		.mem_rom_upload,
		.mem_done,
		.mem_fault,
		.mem_rdata,
		.mem_initialized,
		.mmio_addr,
		.mmio_wdata,
		.mmio_lanes,
		.mmio_write,
		.slot0_sel,
		.slot0_rdata,
		.slot0_status,
		.slot1_sel,
		.slot1_rdata,
		.slot1_status,
		.slot2_sel,
		.slot2_rdata,
		.slot2_status,
		.slot3_sel,
		.slot3_rdata,
		.slot3_status,
		.gfx_aux_irq6,
		.gfx_aux_irq9,
		.gfx_aux_irq10,
		.gfx_aux_initialized,
		.snd_aux_irq5,
		.disk_aux_advance,
		.disk_aux_irq3,
		.sys_aux_advance,
		.sys_aux_events,
		.sys_aux_irq,
		.boot_req,
		.boot_rom_upload,
		.boot_addr,
		.boot_lanes,
		.boot_wdata,
		.boot_done,
		.boot_fault,
		.sup_quiesce,
		.sup_quiesced,
		.sup_start_ready);

	// The CSC owns the only RAM cache. Count local waits here, never in the CPU.
	logic [1:0] age;
	always_ff @(posedge clk_c) begin
		if (cold || !mem_req || mem_done) age<=0;
		else if (age!=2) age<=age+1'b1;
	end
	assign initialized=mem_initialized;
	cons32_psx_port #(.RAM_BITS(RAM_BITS),.SOUND_BITS(SOUND_BITS),.ROM_BITS(ROM_BITS)) ram (
		.clk_mem,.clk_pin,.cpu_clk,.power_reset(cold),.cpu_reset(guest_reset && !boot_req),
		.burst(mem_burst),.extra_wdata(mem_extra_wdata),.extra_rdata(mem_extra_rdata),
		.rom_upload(mem_rom_upload),.age,.initialized(mem_initialized),
		.command(!mem_req ? 2'd0 : mem_write ? 2'd2 : 2'd1),.address(mem_addr),.wdata(mem_wdata),
		.lanes(mem_lanes),.ready(mem_done),.error(mem_fault),.rdata(mem_rdata),
		.aux_valid(pcm_valid),.aux_write(pcm_write),.aux_word(pcm_word),.aux_data(pcm_wdata),
		.aux_accept(pcm_accept),.aux_reply(pcm_reply),.aux_q(pcm_rdata),
		.SDRAM_CLK,.SDRAM_nRAS,.SDRAM_nCAS,.SDRAM_nWE,.SDRAM_nCS,.SDRAM_A,.SDRAM_BA,.SDRAM_DQ);
	wire text_selected;
	v2_review_pkg::scaler_fwd_t raw_scaler;
	// Select the existing MiSTer video input during a scaler blank.
	// Keep FB_VBL connected to V2 even when text is on screen.
	logic [1:0] mode_sync, blank_sync;
	logic text_active;
	always_ff @(posedge gfx_clk) begin
		if (reset) begin mode_sync<=0; blank_sync<=0; text_active<=0; end
		else begin
			mode_sync <= {mode_sync[0], text_selected};
			blank_sync <= {blank_sync[0], scaler_rev.FB_VBL};
			if (blank_sync[1]) text_active <= mode_sync[1];
		end
	end
	always_comb begin
		scaler_fwd = raw_scaler;
		scaler_fwd.FB_EN = raw_scaler.FB_EN && !text_active;
		scaler_fwd.FB_FORCE_BLANK = 1'b0;
	end

	cons32_csc_graphics gfx (.clk_c,.clk_g,.cold,.guest_reset,
		.ddram_fwd,.ddram_rev,.scaler_fwd(raw_scaler),.scaler_rev,
		.mmio_addr,
		.mmio_wdata,
		.mmio_lanes,
		.mmio_write,
		.slot0_sel,
		.slot0_rdata,
		.slot0_status,
		.gfx_aux_irq6,
		.gfx_aux_irq9,
		.gfx_aux_irq10,
		.gfx_aux_initialized);
	cons32_csc_sound sound (.clk_c,.clk_g,.clk_m,.guest_reset,.left(audio_left),.right(audio_right),
		.mmio_addr,
		.mmio_wdata,
		.mmio_lanes,
		.mmio_write,
		.slot1_sel,
		.slot1_rdata,
		.slot1_status,
		.snd_aux_irq5,
		.pcm_valid,
		.pcm_write,
		.pcm_word,
		.pcm_wdata,
		.pcm_accept,
		.pcm_reply,
		.pcm_rdata);
	cons32_csc_disk storage (.clk_c,.guest_reset,.mount,.readonly_image,.ack,.buffer_wr,.image_bytes,
		.buffer_addr,.buffer_data,.buffer_q,.sd_lba,.sd_rd,.sd_wr,
		.mmio_addr,
		.mmio_wdata,
		.mmio_lanes,
		.mmio_write,
		.slot2_sel,
		.slot2_rdata,
		.slot2_status,
		.disk_aux_advance,
		.disk_aux_irq3);
	cons32_csc_system devices (.clk_c,.guest_reset,.video_clk,.push(input_push),.event_word,
		.text_selected,.hs,.vs,.de,.rgb,
		.mmio_addr,
		.mmio_wdata,
		.mmio_lanes,
		.mmio_write,
		.slot3_sel,
		.slot3_rdata,
		.slot3_status,
		.edge_time,
		.sys_aux_advance,
		.sys_aux_events,
		.sys_aux_irq);
endmodule
