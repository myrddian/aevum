// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module v2_review (
	input wire clk,
	input wire reset,
	input v2_review_pkg::guest_fwd_t guest_fwd,
	output v2_review_pkg::guest_rev_t guest_rev,
	input v2_review_pkg::timebase_fwd_t timebase_fwd,
	output v2_review_pkg::timebase_rev_t timebase_rev,
	output v2_review_pkg::ddram_fwd_t ddram_fwd,
	input v2_review_pkg::ddram_rev_t ddram_rev,
	output v2_review_pkg::scaler_fwd_t scaler_fwd,
	input v2_review_pkg::scaler_rev_t scaler_rev
);
	v2_review_pkg::host_fwd_t host_fwd;
	v2_review_pkg::write_data_fwd_t write_data_fwd;
	v2_review_pkg::editing_fwd_t editing_fwd;
	wire editing_rev_initialized;
	wire editing_rev_ready;
	wire editing_rev_copying;
	wire [31:0] editing_rev_data;
	wire copper_bus_fwd_request;
	wire copper_bus_fwd_commit_io;
	wire copper_bus_rev_initialized;
	wire copper_bus_rev_locked;
	wire [31:0] copper_bus_rev_data;
	v2_review_pkg::compose_bus_fwd_t compose_bus_fwd;
	wire compose_bus_rev_initialized;
	wire [31:0] compose_bus_rev_data;
	v2_review_pkg::palette_bus_fwd_t palette_bus_fwd;
	v2_review_pkg::palette_bus_rev_t palette_bus_rev;
	v2_review_pkg::blank_fwd_t blank_fwd;
	v2_review_pkg::apply_fwd_t apply_fwd;
	v2_review_pkg::enabled_fwd_t enabled_fwd;
	v2_review_pkg::view_fwd_t view_fwd;
	v2_review_pkg::picture_fwd_t picture_fwd;
	v2_review_pkg::dispatch_fwd_t dispatch_fwd;
	v2_review_pkg::dispatch_rev_t dispatch_rev;
	v2_review_pkg::validation_fwd_t validation_fwd;
	v2_review_pkg::issue_fwd_t issue_fwd;
	v2_review_pkg::shade_fwd_t shade_fwd;
	v2_review_pkg::copy_fwd_t copy_fwd;
	v2_review_pkg::local_fwd_t local_fwd;
	v2_review_pkg::local_rev_t local_rev;
	v2_review_pkg::local_copy_fwd_t local_copy_fwd;
	v2_review_pkg::local_copy_rev_t local_copy_rev;
	v2_review_pkg::scrub_fwd_t scrub_fwd;
	v2_review_pkg::demand_fwd_t demand_fwd, pp_demand, download_fwd;
	v2_review_pkg::demand_rev_t pp_reply, download_rev;
	wire download_busy;
	v2_review_pkg::demand_rev_t demand_rev;
	v2_review_pkg::upload_fwd_t upload_fwd;
	v2_review_pkg::upload_rev_t upload_rev;
	v2_review_pkg::moves_fwd_t moves_fwd;
	v2_review_pkg::moves_rev_t moves_rev;
	v2_review_pkg::state_word_fwd_t state_word_fwd;
	v2_review_pkg::scan_begin_fwd_t scan_begin_fwd;
	v2_review_pkg::scan_fwd_t scan_fwd;
	v2_review_pkg::indexed_fwd_t indexed_fwd;
	v2_review_pkg::indexed_rev_t indexed_rev;
	v2_review_pkg::colour_fwd_t colour_fwd;
	v2_review_pkg::colour_rev_t colour_rev;
	v2_review_pkg::rgb_fwd_t rgb_fwd;
	v2_review_pkg::rgb_rev_t rgb_rev;
	v2_review_pkg::read_data_fwd_t read_data_fwd;
	v2_review_pkg::video_fwd_t video_fwd;
	v2_review_pkg::video_rev_t video_rev;
	v2_review_pkg::fill_fwd_t fill_fwd;
	v2_review_pkg::fill_rev_t fill_rev;
	v2_review_pkg::transfer_fwd_t transfer_fwd;
	v2_review_pkg::transfer_rev_t transfer_rev;
	v2_review_pkg::draining_fwd_t draining_fwd;
	wire draining_rev_take;
	wire draining_rev_visible;
	wire draining_rev_fault;
	v2_review_pkg::cache_fwd_t cache_fwd;
	v2_review_pkg::protection_fwd_t protection_fwd;
	v2_review_pkg::protection_rev_t protection_rev;
	v2_review_pkg::backend_fwd_t backend_fwd;
	v2_review_pkg::backend_rev_t backend_rev;
	v2_review_pkg::startup_fwd_t startup_fwd;
	// A severe fault resets the engines and, after a scanout fault, the
	// display pipeline. The fabric, DDR bridge, Copper and palette keep running.
	wire engine_reset, scan_reset;
	wire engine_clear = reset || engine_reset;
	wire scan_clear = reset || scan_reset;
	vr_blitter u_blitter (
		.clk(clk), .reset(engine_clear),
		.issue_fwd(issue_fwd),
		.copy_fwd(copy_fwd),
		.local_copy_fwd(local_copy_fwd),
		.local_copy_rev(local_copy_rev),
		.read_data_fwd(read_data_fwd),
		.transfer_fwd(transfer_fwd),
		.transfer_rev(transfer_rev)
	);
	linear_display u_compose (
		.clk(clk), .reset(scan_clear),
		.host_fwd(host_fwd),
		.write_data_fwd(write_data_fwd),
		.compose_bus_fwd(compose_bus_fwd),
		.compose_bus_rev_initialized(compose_bus_rev_initialized),
		.compose_bus_rev_data(compose_bus_rev_data),
		.blank_fwd(blank_fwd),
		.apply_fwd(apply_fwd),
		.enabled_fwd(enabled_fwd),
		.view_fwd(view_fwd),
		.picture_fwd(picture_fwd),
		.moves_fwd(moves_fwd),
		.moves_rev(moves_rev),
		.state_word_fwd(state_word_fwd),
		.scan_begin_fwd(scan_begin_fwd),
		.scan_fwd(scan_fwd),
		.indexed_fwd(indexed_fwd),
		.indexed_rev(indexed_rev),
		.colour_fwd(colour_fwd),
		.colour_rev(colour_rev)
	);
	vr_control u_control (
		.download_fwd,.download_rev,.download_busy,
		.clk(clk), .reset(reset),
		.guest_fwd(guest_fwd),
		.guest_rev(guest_rev),
		.timebase_fwd(timebase_fwd),
		.timebase_rev(timebase_rev),
		.host_fwd(host_fwd),
		.write_data_fwd(write_data_fwd),
		.editing_fwd(editing_fwd),
		.editing_rev_initialized(editing_rev_initialized),
		.editing_rev_ready(editing_rev_ready),
		.editing_rev_copying(editing_rev_copying),
		.editing_rev_data(editing_rev_data),
		.copper_bus_fwd_request(copper_bus_fwd_request),
		.copper_bus_fwd_commit_io(copper_bus_fwd_commit_io),
		.copper_bus_rev_initialized(copper_bus_rev_initialized),
		.copper_bus_rev_locked(copper_bus_rev_locked),
		.copper_bus_rev_data(copper_bus_rev_data),
		.compose_bus_fwd(compose_bus_fwd),
		.compose_bus_rev_initialized(compose_bus_rev_initialized),
		.compose_bus_rev_data(compose_bus_rev_data),
		.palette_bus_fwd(palette_bus_fwd),
		.palette_bus_rev(palette_bus_rev),
		.blank_fwd(blank_fwd),
		.apply_fwd(apply_fwd),
		.view_fwd(view_fwd),
		.picture_fwd(picture_fwd),
		.dispatch_fwd(dispatch_fwd),
		.dispatch_rev(dispatch_rev),
		.validation_fwd(validation_fwd),
		.scrub_fwd(scrub_fwd),
		.upload_fwd(upload_fwd),
		.upload_rev(upload_rev),
		.protection_fwd(protection_fwd),
		.protection_rev(protection_rev),
		.startup_fwd(startup_fwd),
		.engine_reset(engine_reset),
		.scan_reset(scan_reset)
	);
	stream_copper u_copper (
		.clk(clk), .reset(reset),
		.host_fwd(host_fwd),
		.write_data_fwd(write_data_fwd),
		.copper_bus_fwd_request(copper_bus_fwd_request),
		.copper_bus_fwd_commit_io(copper_bus_fwd_commit_io),
		.copper_bus_rev_initialized(copper_bus_rev_initialized),
		.copper_bus_rev_locked(copper_bus_rev_locked),
		.copper_bus_rev_data(copper_bus_rev_data),
		.apply_fwd(apply_fwd),
		.enabled_fwd(enabled_fwd),
		.moves_fwd(moves_fwd),
		.moves_rev(moves_rev)
	);
	vr_cp u_cp (
		.clk(clk), .reset(engine_clear),
		.host_fwd(host_fwd),
		.write_data_fwd(write_data_fwd),
		.editing_fwd(editing_fwd),
		.editing_rev_initialized(editing_rev_initialized),
		.editing_rev_ready(editing_rev_ready),
		.editing_rev_copying(editing_rev_copying),
		.editing_rev_data(editing_rev_data),
		.dispatch_fwd(dispatch_fwd),
		.dispatch_rev(dispatch_rev),
		.validation_fwd(validation_fwd),
		.issue_fwd(issue_fwd),
		.shade_fwd(shade_fwd),
		.copy_fwd(copy_fwd)
	);
	vr_ddr_bridge u_ddr_bridge (
		.clk(clk), .reset(reset),
		.backend_fwd(backend_fwd),
		.backend_rev(backend_rev),
		.startup_fwd(startup_fwd),
		.ddram_fwd(ddram_fwd),
		.ddram_rev(ddram_rev)
	);
	vr_drain u_drain (
		.clk(clk), .reset(engine_clear),
		.write_data_fwd(write_data_fwd),
		.upload_fwd(upload_fwd),
		.upload_rev(upload_rev),
		.draining_fwd(draining_fwd),
		.draining_rev_take(draining_rev_take),
		.draining_rev_visible(draining_rev_visible),
		.draining_rev_fault(draining_rev_fault)
	);
	vr_fabric u_fabric (
		.clk(clk), .reset(reset),
		.read_data_fwd(read_data_fwd),
		.video_fwd(video_fwd),
		.video_rev(video_rev),
		.fill_fwd(fill_fwd),
		.fill_rev(fill_rev),
		.transfer_fwd(transfer_fwd),
		.transfer_rev(transfer_rev),
		.draining_fwd(draining_fwd),
		.draining_rev_take(draining_rev_take),
		.draining_rev_visible(draining_rev_visible),
		.draining_rev_fault(draining_rev_fault),
		.cache_fwd(cache_fwd),
		.protection_fwd(protection_fwd),
		.protection_rev(protection_rev),
		.backend_fwd(backend_fwd),
		.backend_rev(backend_rev)
	);
	wire load_palette = issue_fwd.valid && issue_fwd.op == 0 && issue_fwd.payload[40:32] == 128;
	v2_review_pkg::shade_fwd_t pp_shade;
	v2_review_pkg::issue_fwd_t pp_issue;
	always_comb begin
		pp_issue = issue_fwd;
		shade_fwd = pp_shade;
		if (load_palette) begin
			pp_issue.valid = 0;
			shade_fwd.ready = !palette_bus_fwd.hold_load;
		end
	end
	logic palette_write;
	logic [31:0] palette_word;
	always_ff @(posedge clk) begin
		palette_write <= !engine_clear && load_palette && !palette_bus_fwd.hold_load;
		palette_word <= issue_fwd.payload[31:0];
	end
	vr_palette u_palette (
		.load_valid(palette_write),
		.load_data(palette_word),
		.clk(clk), .reset(reset),
		.host_fwd(host_fwd),
		.write_data_fwd(write_data_fwd),
		.palette_bus_fwd(palette_bus_fwd),
		.palette_bus_rev(palette_bus_rev),
		.blank_fwd(blank_fwd),
		.apply_fwd(apply_fwd),
		.enabled_fwd(enabled_fwd),
		.state_word_fwd(state_word_fwd),
		.scan_begin_fwd(scan_begin_fwd),
		.colour_fwd(colour_fwd),
		.colour_rev(colour_rev),
		.rgb_fwd(rgb_fwd),
		.rgb_rev(rgb_rev)
	);
	vr_pp u_pp (
		.clk(clk), .reset(engine_clear),
		.issue_fwd(pp_issue),
		.shade_fwd(pp_shade),
		.local_fwd(local_fwd),
		.local_rev(local_rev),
		.demand_fwd(pp_demand),
		.demand_rev(pp_reply)
	);
	assign demand_fwd = download_busy ? download_fwd : pp_demand;
	assign pp_reply = download_busy ? '0 : demand_rev;
	assign download_rev = download_busy ? demand_rev : '0;
	vr_scanout u_scanout (
		.clk(clk), .reset(scan_clear),
		.view_fwd(view_fwd),
		.scan_begin_fwd(scan_begin_fwd),
		.scan_fwd(scan_fwd),
		.indexed_fwd(indexed_fwd),
		.indexed_rev(indexed_rev),
		.rgb_fwd(rgb_fwd),
		.rgb_rev(rgb_rev),
		.read_data_fwd(read_data_fwd),
		.video_fwd(video_fwd),
		.video_rev(video_rev),
		.scaler_fwd(scaler_fwd),
		.scaler_rev(scaler_rev)
	);
	vr_scratch u_scratch (
		.clk(clk), .reset(engine_clear),
		.local_fwd(local_fwd),
		.local_rev(local_rev),
		.local_copy_fwd(local_copy_fwd),
		.local_copy_rev(local_copy_rev),
		.demand_fwd(demand_fwd),
		.demand_rev(demand_rev),
		.read_data_fwd(read_data_fwd),
		.fill_fwd(fill_fwd),
		.fill_rev(fill_rev),
		.cache_fwd(cache_fwd),
		.scrub_fwd(scrub_fwd)
	);
endmodule
