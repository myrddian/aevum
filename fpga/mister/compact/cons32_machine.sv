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
	input logic clk_mem, cold, warm, download, native_dl, rom_dl, wr,
	output wire file_wait,
	input logic [26:0] file_address,
	input logic [15:0] file_data,
	input logic input_push, mount, readonly_image, ack, buffer_wr,
	input logic [31:0] event_word,
	input logic [63:0] image_bytes,
	input logic [7:0] buffer_addr,
	input logic [15:0] buffer_data,
	output wire [31:0] sd_lba,
	output wire sd_rd, sd_wr,
	output wire [15:0] buffer_q,
	output wire cpu_clk, initialized, loaded,
	output wire [2:0] phase,
	output wire signed [15:0] audio_left, audio_right,
	output wire SDRAM_CLK, SDRAM_nRAS, SDRAM_nCAS, SDRAM_nWE, SDRAM_nCS,
	output wire [12:0] SDRAM_A,
	output wire [1:0] SDRAM_BA,
	inout wire [15:0] SDRAM_DQ
);
	wire ready, error;
	wire [31:0] bus_waited;
	wire ram_ready, ram_error, irq, advance;
	wire aux_valid, aux_write, aux_accept, aux_reply;
	wire [2:0] reason, io_reason;
	wire io_sel, io_error;
	wire [3:0] io_events;
	wire seq_irq;
	wire [31:0] io_q;
	wire [15:0] aux_word;
	wire [31:0] aux_data, aux_q, ram_q;
	wire [1:0] command;
	wire [3:0] lanes;
	wire [31:0] address, wdata, rdata;
	wire native_stall, native_hold, native_req, rom_stall, rom_hold, rom_req;
	wire [31:0] native_addr, native_data, rom_addr, rom_data;
	wire [3:0] native_lanes, rom_lanes;
	wire programming = native_hold || rom_hold;
	wire host_req = native_req || rom_req;
	assign file_wait = native_stall || rom_stall;
	wire reset = !initialized || !loaded || warm || download || programming;
	// The memory divider starts first. Release the loaders on their own
	// clock so memory-clock reset removal does not fan out into CPU state.
	logic [1:0] loader_reset = '1;
	always_ff @(posedge cpu_clk or posedge cold)
		if (cold) loader_reset <= '1;
		else loader_reset <= {loader_reset[0],1'b0};
	wire video_sel, video_ack, video_fault, gfx_up, irq6, irq9, irq10;
	wire [2:0] video_reason;
	wire [31:0] video_q;
	// Wait once per boot. Graphics owns neither reset nor its release.
	logic gfx_seen, guest_started;
	always_ff @(posedge cpu_clk) begin
		if (reset) begin
			gfx_seen <= 0;
			guest_started <= 0;
		end else begin
			gfx_seen <= gfx_up;
			if (gfx_seen) guest_started <= 1;
		end
	end
	wire [1:0] age;
	wire sound_sel = address[31:12] == 20'hf005b;
	wire irq_sel = address[31:4] == 28'hf005a00 && address[3:0] < 12;
	wire peripheral = sound_sel || irq_sel;
	// Probe the graphics decoder with a stable CPU-side transaction. Leave
	// direct system I/O alone. Unclaimed addresses still fault at the RAM bus.
	wire probe = command != 0 && age == 0 && address[31:24] == 8'hf0 && !io_sel && !peripheral;
	v2_review_pkg::guest_fwd_t request;
	always_ff @(posedge cpu_clk) begin
		if (reset) request.command <= 0;
		else if (probe) request <= {command,address,lanes,wdata};
		else if (!video_sel || video_ack || command == 0 || age == 0) request.command <= 0;
	end
	// Retire a video beat once, on the CPU side of the clock boundary.
	// An age-zero replacement after a prefetch redirect starts a new beat.
	logic video_pending, gfx_fault;
	logic [2:0] gfx_reason;
	logic [31:0] gfx_q;
	wire gfx_ack = video_pending && age != 0 && command != 0;
	wire gfx_sel = probe || (age != 0 && video_sel) || gfx_ack;
	always_ff @(posedge cpu_clk) begin
		video_pending <= !reset && age != 0 && video_sel && video_ack;
		if (video_ack) begin
			gfx_q <= video_q;
			gfx_fault <= video_fault;
			gfx_reason <= video_reason;
		end
	end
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
	cons32_video_port video(.clk(gfx_clk), .cpu_clk, .power_reset(cold), .machine_reset(reset),
		.command(request.command),.address(request.address),.lanes(request.lanes),
		.wdata(request.wdata),
		.selected(video_sel),.ready(video_ack),.fault(video_fault),.reason(video_reason),.rdata(video_q),
		.initialized(gfx_up),.irq6,.irq9,.irq10,
		.ddram_fwd,.ddram_rev,.scaler_fwd(raw_scaler),.scaler_rev);
	cons32_native_loader #(.RAM_BITS(RAM_BITS)) native_file (.clk(cpu_clk), .cold(loader_reset[1]), .initialized,
		.download(native_dl), .wr, .ready(ram_ready && !rom_req), .file_address, .file_data, .stall(native_stall),
		.hold_cpu(native_hold), .request(native_req), .address(native_addr), .data(native_data), .lanes(native_lanes));
	cons32_native_loader #(.RAM_BITS(ROM_BITS), .ROM(1)) rom_file (.clk(cpu_clk), .cold(loader_reset[1]), .initialized,
		.download(rom_dl), .wr, .ready(ram_ready), .file_address, .file_data, .stall(rom_stall),
		.hold_cpu(rom_hold), .request(rom_req), .address(rom_addr), .data(rom_data), .lanes(rom_lanes));
	cons32_dual_soc #(.RAM_BITS(RAM_BITS)) soc (
		.clk(cpu_clk), .reset, .cold(loader_reset[1]), .irq, .boot_hold(!guest_started), .event_irq(seq_irq), .advance,
		.download, .wr, .file_address, .file_data, .loaded, .phase, .address, .wdata,
		.command, .waited(age), .lanes, .rdata, .ready, .bus_fault(error), .bus_refusal(reason));
	assign bus_waited = {30'd0,age};
	// Disk and text RAM addresses are stable by mid-cycle.
	cons32_system_io #(.RAM_BITS(RAM_BITS)) devices (.clk(cpu_clk), .clk_mem(!cpu_clk), .reset, .advance, .cmd(command),
		.address, .data(wdata), .lanes, .push(input_push), .event_word, .mount, .readonly_image,
		.image_bytes, .ack, .buffer_wr, .buffer_addr, .buffer_data, .buffer_q, .sd_lba, .sd_rd, .sd_wr,
		.selected(io_sel), .error(io_error), .refusal(io_reason), .text_selected,.readback(io_q), .irq_events(io_events));
	wire text_write = !reset && advance && command == 2 && !io_error &&
		address >= 32'hf0057000 && address < 32'hf00582c0;
	cons32_boot_video boot_video(.cpu_clk,.video_clk,.write_text(text_write),
		.word_index(address[12:2]-11'h400),.lanes,.data(wdata),.hs,.vs,.de,.rgb);
	wire malformed = address[1:0] != 0 || lanes == 0 || command == 3;
	wire access = advance && command != 0 && !malformed && lanes == 15;
	wire writing = command == 2;
	wire sample_event, sound_done, sound_error, irq_refused;
	wire [31:0] sound_q;
	wire [2:0] sound_reason;
	wire [10:0] irq_q;
	cons32_irq interrupts (.clk(cpu_clk),.reset,.request(access && irq_sel),.write(writing),
		.regno(address[3:2]),.data(wdata[10:0]),
		.events({irq10,irq9,seq_irq,1'b0,irq6,sample_event,1'b0,io_events}),
		.readback(irq_q),.refused(irq_refused),.irq);

	wire sound_request = access && sound_sel;
	cons32_audio_endpoint audio (.clk(cpu_clk), .clk_mem, .reset,
		.request(sound_request), .write(writing), .offset(address[11:0]), .data(wdata),
		.ready(sound_done), .error(sound_error), .irq(sample_event),
		.refusal(sound_reason), .rdata(sound_q), .left(audio_left), .right(audio_right),
		.aux_valid, .aux_write, .aux_word, .aux_data, .aux_accept, .aux_reply, .aux_q);

	wire [2:0] local_reason = command == 0 || malformed ? 3'd0 : lanes != 15 ? 3'd2 :
		irq_sel ? {2'd0,irq_refused} : sound_reason;
	wire [31:0] refusal_mask = {{8{lanes[3]}},{8{lanes[2]}},{8{lanes[1]}},{8{lanes[0]}}};
	wire [31:0] local_q = command != 1 || malformed ? 0 :
		local_reason != 0 ? refusal_mask : irq_sel ? {21'd0,irq_q} : sound_q;
	wire local_ready = !reset && command != 0 && (malformed || lanes != 15 || irq_sel || sound_done);
	assign reason = gfx_sel ? (gfx_ack ? gfx_reason : 3'd0) : io_sel ? io_reason : peripheral ? local_reason : 3'd0;
	assign ready = gfx_sel ? gfx_ack : io_sel ? !reset && command != 0 : peripheral ? local_ready : ram_ready;
	assign rdata = gfx_sel ? gfx_q : io_sel ? io_q : peripheral ? local_q : ram_q;
	assign error = gfx_sel ? gfx_ack && gfx_fault : io_sel ? io_error :
		peripheral ? malformed || (sound_sel && sound_error) : ram_error;
	cons32_sdram #(.RAM_BITS(RAM_BITS), .SOUND_BITS(SOUND_BITS), .ROM_BITS(ROM_BITS), .BUS_AGE(1)) ram (
		.external_age(!programming), .age(bus_waited >= 2 ? 2'd2 : bus_waited[1:0]),
		.clk_mem, .power_reset(cold), .cpu_reset(reset && !programming), .rom_upload(rom_req),
		.host_hold(download),
		.command(programming ? (host_req ? 2'd2 : 2'd0) : gfx_sel || peripheral || io_sel ? 2'd0 : command),
		.address(programming ? (rom_req ? 32'hfffe0000 | rom_addr : native_addr) : address),
		.wdata(programming ? (rom_req ? rom_data : native_data) : wdata),
		.lanes(programming ? (rom_req ? rom_lanes : native_lanes) : lanes),
		.cpu_clk, .initialized, .ready(ram_ready), .error(ram_error), .rdata(ram_q),
		.aux_valid, .aux_write, .aux_word, .aux_data, .aux_accept, .aux_reply, .aux_q,
		.SDRAM_CLK, .SDRAM_nRAS, .SDRAM_nCAS, .SDRAM_nWE, .SDRAM_nCS,
		.SDRAM_A, .SDRAM_BA, .SDRAM_DQ);
endmodule
