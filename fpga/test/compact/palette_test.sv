// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module palette_test;
	import v2_review_pkg::*;
	bit clk, reset=1;
	always #5 clk=!clk;
	palette_bus_fwd_t bus;
	palette_bus_rev_t reply;
	scan_begin_fwd_t scan;
	colour_fwd_t pixel;
	colour_rev_t accept;
	rgb_fwd_t output_pixel;
	rgb_rev_t consumer;
	vr_palette dut (
		.clk, .reset, .load_valid('0), .load_data('0),
		.host_fwd({15'd0,4'hf}), .write_data_fwd(32'h123456),
		.palette_bus_fwd(bus), .palette_bus_rev(reply),
		.blank_fwd('0), .apply_fwd('0), .enabled_fwd('0), .state_word_fwd('0),
		.scan_begin_fwd(scan), .colour_fwd(pixel), .colour_rev(accept),
		.rgb_fwd(output_pixel), .rgb_rev(consumer)
	);

	initial begin
		bus='0;
		pixel='0;
		consumer='0;
		scan='0;
		@(negedge clk);
		reset=0;
		repeat (258) @(negedge clk);
		assert(reply.initialized && reply.data==0);
		// Change live entry zero, preserving its previous black for Copper.
		bus.commit_io=1;
		@(negedge clk);
		bus.commit_io=0;
		pixel.valid=1;
		repeat (2) begin
			assert(accept.ready && !output_pixel.valid);
			@(negedge clk);
			pixel.copper=1;
			repeat (3) begin
				assert(!accept.ready && output_pixel.valid && output_pixel.rgb=='h123456);
				@(negedge clk);
			end
			consumer.ready=1;
			@(negedge clk);
			assert(output_pixel.valid && output_pixel.rgb==0);
			// A simultaneous RAM read may complete but must never become valid.
			pixel.copper=0;
			scan.cancel=1;
			#1;
			assert(!accept.ready && !output_pixel.valid);
			@(negedge clk);
			scan='0;
			consumer.ready=0;
			#1;
		end
		@(negedge clk);
		assert(output_pixel.valid && !accept.ready);
		scan.restart=1;
		@(negedge clk);
		scan='0;
		pixel='0;
		@(negedge clk);
		assert(accept.ready && !output_pixel.valid);
		$display("PASS palette live and saved reads, held pixel, cancel on read and stalled restart");
		$finish;
	end
endmodule
