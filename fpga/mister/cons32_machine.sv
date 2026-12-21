// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_machine #(parameter integer RAM_BITS = 24, SOUND_BITS = 21, ROM_BITS = 17,
                        parameter bit LEGACY_LISTS = 0, WITH_WAIT = 0) (
	input logic clk_mem, cold, warm, download, native_dl, rom_dl, wr,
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
	output wire cpu_clk, initialized, loaded,
	output wire [2:0] phase,
	output wire signed [15:0] audio_left, audio_right,
	output wire SDRAM_CLK, SDRAM_nRAS, SDRAM_nCAS, SDRAM_nWE, SDRAM_nCS,
	output wire [12:0] SDRAM_A,
	output wire [1:0] SDRAM_BA,
	inout wire [15:0] SDRAM_DQ
);
	wire ready, error, list_owner;
	wire [31:0] bus_waited;
	wire audio_sel, audio_error, ram_ready, ram_error, irq, guest_edge;
	wire aux_valid, aux_write, aux_urgent, aux_accept, aux_reply, aux_other;
	wire [2:0] reason, audio_reason, io_reason;
	wire io_sel, io_error;
	wire [3:0] io_events;
	wire seq_sel, seq_error, seq_irq, start_disk, disk_locked, console_locked, disk_idle, disk_done, disk_failed;
	wire [31:0] disk_target, console_target, seq_q, ingress;
	wire [2:0] seq_reason;
	wire frame;
	wire [17:0] sample_phase;
	wire [31:0] io_q;
	wire [18:0] aux_word;
	wire [31:0] aux_data, aux_q, audio_q, ram_q;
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
	cons32_native_loader #(.RAM_BITS(RAM_BITS)) native_file (.clk(cpu_clk), .cold, .initialized,
		.download(native_dl), .wr, .ready(ram_ready && !rom_req), .file_address, .file_data, .stall(native_stall),
		.hold_cpu(native_hold), .request(native_req), .address(native_addr), .data(native_data), .lanes(native_lanes));
	cons32_native_loader #(.RAM_BITS(ROM_BITS), .ROM(1)) rom_file (.clk(cpu_clk), .cold, .initialized,
		.download(rom_dl), .wr, .ready(ram_ready), .file_address, .file_data, .stall(rom_stall),
		.hold_cpu(rom_hold), .request(rom_req), .address(rom_addr), .data(rom_data), .lanes(rom_lanes));
	wire advance = !reset && phase != 3 && phase != 4;
	generate if (LEGACY_LISTS) begin : legacy
		wire control_we, dispatch_we, accepted;
		wire next_busy, stopping, cpu_ready, list_complete, choose_write, deny_own, deny_prefetch;
		wire [1:0] cpu_cmd, owner, choose;
		wire [3:0] cpu_lanes, timed, critical, urgent, normal;
		wire [31:0] cpu_addr, cpu_data, cpu_waited, choose_addr, choose_data;
		wire [11:0] program_addr;
		wire [63:0] program_data;
		cons32_download loader (.clk(cpu_clk), .reset(cold), .download, .wr, .address(file_address),
			.data(file_data), .accepted, .loaded, .control_we, .dispatch_we, .program_addr, .program_data);
		cons32_cpu #(.ARBITRATED_BUS(1)) cpu (.clk(cpu_clk), .reset, .host_hold(download), .control_we, .dispatch_we,
			.program_addr, .program_data, .program_accepted(accepted), .bus_ready(cpu_ready), .bus_error(!list_owner && error),
			.bus_refused(!list_owner && (audio_sel || io_sel || seq_sel) && reason != 0), .refusal_reason({5'd0,reason}),
			.irq, .deny_own, .deny_prefetch, .next_edge(), .next_busy, .stopping,
			.bus_rdata(rdata), .external_write(list_complete && !error && reason == 0 && command == 2 &&
			                                   address < (32'd1 << RAM_BITS)),
			.external_store(1'b1), .external_addr(address), .external_length(32'd4), .external_data(wdata),
			.bus_command(cpu_cmd), .bus_addr(cpu_addr), .bus_wdata(cpu_data), .bus_waited(cpu_waited), .bus_lanes(cpu_lanes),
			.phase, .event_code());
		cons32_list_bus arbiter (.clk(cpu_clk), .reset, .advance, .terminal_edge(stopping), .cpu_command(cpu_cmd),
			.cpu_address(cpu_addr), .cpu_data, .cpu_waited, .cpu_lanes, .cpu_busy_next(next_busy), .ready,
			.lock_wait(1'b0), .discard_after_tick(1'b0), .timed, .critical, .urgent, .normal, .deny_own, .deny_prefetch,
			.grant(), .selected(choose), .list_write(choose_write), .list_address(choose_addr), .list_data(choose_data),
			.list_owner, .owner_channel(owner), .cpu_ready, .list_complete, .command, .address,
			.wdata, .waited(bus_waited), .lanes);
		cons32_list_engine #(.RAM_BITS(RAM_BITS)) lists (.clk(cpu_clk), .reset, .advance, .frame, .list_owner,
			.complete_beat(list_complete), .failed_beat(error || reason != 0), .owner, .select_req(choose),
			.cmd(command), .address, .data(wdata), .bus_q(rdata), .lanes, .sound_phase(sample_phase), .disk_idle, .disk_done,
			.disk_failed, .selected(seq_sel), .error(seq_error), .event_irq(seq_irq), .start_disk, .disk_locked,
			.console_locked, .disk_target, .console_target, .ingress, .timed, .critical, .urgent, .normal,
			.request_write(choose_write), .request_addr(choose_addr), .request_data(choose_data),
			.readback(seq_q), .refusal(seq_reason));
	end else begin : one_list
		wire [1:0] age;
		cons32_single_soc #(.RAM_BITS(RAM_BITS), .WITH_WAIT(WITH_WAIT)) soc (
			.clk(cpu_clk), .reset, .cold, .irq,
			.download, .wr, .file_address, .file_data, .loaded, .phase, .address, .wdata,
			.command, .waited(age), .lanes, .rdata, .ready, .bus_fault(error), .bus_refusal(reason));
		assign bus_waited = {30'd0,age};
		// Only the legacy lists own peripheral locks, timed ingress and event publication.
		assign {list_owner,seq_sel,seq_error,seq_irq,start_disk,disk_locked,console_locked} = '0;
		assign {disk_target,console_target,seq_q,ingress,seq_reason} = '0;
	end endgenerate
	cons32_system_io #(.RAM_BITS(RAM_BITS)) devices (.clk(cpu_clk), .clk_mem, .reset, .advance, .cmd(command),
		.list_owner, .start_disk, .disk_target, .disk_locked, .console_locked, .console_target,
		.disk_idle, .disk_done, .disk_failed,
		.address, .data(wdata), .lanes, .push(input_push), .event_word, .mount, .readonly_image,
		.image_bytes, .ack, .buffer_wr, .buffer_addr, .buffer_data, .buffer_q, .sd_lba, .sd_rd, .sd_wr,
		.selected(io_sel), .error(io_error), .refusal(io_reason), .readback(io_q), .irq_events(io_events));
	assign reason = seq_sel ? seq_reason : io_sel ? io_reason : audio_sel ? audio_reason : 0;
	assign ready = audio_sel || io_sel || seq_sel ? !reset && command != 0 : ram_ready;
	assign rdata = seq_sel ? seq_q : io_sel ? io_q : audio_sel ? audio_q : ram_q;
	assign error = seq_sel ? seq_error : io_sel ? io_error : audio_sel ? audio_error : ram_error;
	cons32_audio_bus audio (.clk(cpu_clk), .clk_mem, .cold, .reset,
		.frame, .sample_phase, .pcm_ingress(ingress), .device_events({seq_irq,4'd0,io_events}),
		.advance, .guest_edge, .command, .address, .wdata, .lanes,
		.selected(audio_sel), .irq, .error(audio_error), .reason(audio_reason), .rdata(audio_q),
		.left(audio_left), .right(audio_right), .aux_valid, .aux_write, .aux_urgent, .aux_word, .aux_data,
		.aux_accept, .aux_reply, .aux_other, .aux_q);
	cons32_sdram #(.RAM_BITS(RAM_BITS), .SOUND_BITS(SOUND_BITS), .ROM_BITS(ROM_BITS), .BUS_AGE(1)) ram (
		.external_age(!programming), .age(bus_waited >= 2 ? 2'd2 : bus_waited[1:0]),
		.clk_mem, .power_reset(cold), .cpu_reset(reset && !programming), .rom_upload(rom_req),
		.host_hold(download),
		.command(programming ? (host_req ? 2'd2 : 2'd0) : audio_sel || io_sel || seq_sel ? 2'd0 : command),
		.address(programming ? (rom_req ? 32'hfffe0000 | rom_addr : native_addr) : address),
		.wdata(programming ? (rom_req ? rom_data : native_data) : wdata),
		.lanes(programming ? (rom_req ? rom_lanes : native_lanes) : lanes),
		.cpu_clk, .initialized, .ready(ram_ready), .error(ram_error), .rdata(ram_q), .guest_edge,
		.aux_valid, .aux_write, .aux_urgent, .aux_word, .aux_data, .aux_accept, .aux_reply, .aux_other, .aux_q,
		.SDRAM_CLK, .SDRAM_nRAS, .SDRAM_nCAS, .SDRAM_nWE, .SDRAM_nCS,
		.SDRAM_A, .SDRAM_BA, .SDRAM_DQ);
endmodule
