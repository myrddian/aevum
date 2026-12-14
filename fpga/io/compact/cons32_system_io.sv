// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_system_io #(parameter integer RAM_BITS=24) (
	input logic clk, clk_mem, reset, advance, list_owner, start_disk, disk_locked, console_locked,
	input logic [31:0] disk_target, console_target,
	output wire disk_idle, disk_done, disk_failed,
	input logic [1:0] cmd,
	input logic [31:0] address, data,
	input logic [3:0] lanes,
	input logic push,
	input logic [31:0] event_word,
	input logic mount, readonly_image,
	input logic [63:0] image_bytes,
	input logic ack, buffer_wr,
	input logic [7:0] buffer_addr,
	input logic [15:0] buffer_data,
	output wire [15:0] buffer_q,
	output wire [31:0] sd_lba,
	output wire sd_rd, sd_wr,
	output wire selected, error,
	output logic [2:0] refusal,
	output wire text_selected, output logic [31:0] readback,
	output wire [3:0] irq_events
);
	wire input_page = address[31:12] == 20'hf0051;
	wire timer_page = address[31:12] == 20'hf0052;
	wire disk_page = address[31:12] == 20'hf0054;
	wire size_page = address[31:12] == 20'hf005d;
	wire text_page = address >= 32'hf0057000 && address < 32'hf00582c0;
	// Advertise V2 only. Disk and console DMA services are absent.
	wire features = address == 32'hf005e018;
	wire console_ctl = address >= 32'hf0056000 && address < 32'hf005600c;
	logic [1:0] mode;
	assign text_selected = mode != 0;
	logic [15:0] cursor, style;
	always_ff @(posedge clk) begin
		if (reset) begin mode <= 0; cursor <= 0; style <= 0; end
		else if (advance && console_ctl && cmd == 2 && lanes == 15 && address[1:0] == 0) begin
			case (address[3:2])
				0: mode <= data[1:0];
				1: cursor <= data[15:0];
				2: style <= data[15:0];
				default: ;
			endcase
		end
	end
	assign selected = input_page || timer_page || disk_page || size_page || text_page || features || console_ctl;
	wire [11:0] offset = address[11:0];
	wire [1:0] field = address[3:2];
	wire mapped = console_ctl || features || text_page || (input_page && offset <= 8) || (size_page && offset == 0) ||
	              (timer_page && offset < 32 && field != 3) || (disk_page && offset < 'h210);
	assign error = cmd != 0 && (!mapped || cmd == 3 || lanes == 0 || offset[1:0] != 0);
	wire active = selected && !error && advance && !reset;
	wire locked_disk = !list_owner && disk_locked && cmd == 2 &&
	                   (offset < 'h200 || (lanes == 15 && (offset == 'h200 || offset == 'h208)));
	wire locked_text = !list_owner && console_locked && address >= console_target && address-console_target < 160;
	wire [31:0] text_q;
	cons32_text_rows text_rows (.clk, .clk_mem, .reset,
		.wr(active && text_page && cmd == 2 && !locked_text), .index(11'((address-32'hf0057000)>>2)),
		.lanes, .data, .q(text_q));
	wire put = active && cmd == 2 && lanes == 15;
	wire [2:0] disk_refusal;
	wire [31:0] disk_q, front, dropped;
	wire [5:0] count;
	wire [31:0] period[2], remaining[2];
	wire [1:0] pending;
	wire pop = active && cmd == 1 && lanes == 15 && input_page && field == 1;
	cons32_input_fifo fifo (.clk, .reset, .pop, .push, .event_word, .front, .count, .dropped, .level_irq(irq_events[2]));
	genvar n;
	generate for (n=0; n<2; n=n+1) begin : timers
		wire update = put && timer_page && address[4] == n;
		cons32_timer timer (.clk, .reset, .advance, .write_period(update && field == 0),
			.acknowledge(update && field == 2), .data, .period(period[n]), .remaining(remaining[n]),
			.pending(pending[n]), .expiry(irq_events[n]));
	end endgenerate
	cons32_disk disk (.clk, .clk_mem, .reset, .advance, .list_start(start_disk), .list_target(disk_target),
		.idle(disk_idle), .read_done(disk_done), .read_failed(disk_failed),
		.selected(active && disk_page && !locked_disk), .cmd, .offset(offset[9:0]),
		.lanes, .data, .q(disk_q), .refusal(disk_refusal), .irq_event(irq_events[3]), .mount,
		.readonly_image, .image_bytes, .sd_lba, .sd_rd, .sd_wr, .ack, .buffer_wr, .buffer_addr,
		.buffer_data, .buffer_q);
	always_comb begin
		refusal = 0;
		if (cmd != 0 && !error) begin
			if (disk_page) refusal = locked_disk ? 4 : disk_refusal;
			else if (text_page) refusal = cmd == 2 && locked_text ? 4 : 0;
			else if (lanes != 15) refusal = 2;
			else if (cmd == 2 && (features || input_page || size_page || (timer_page && field == 1))) refusal = 1;
		end
		readback = 0;
		if (cmd == 1 && !error) begin
			if (refusal != 0) readback = {{8{lanes[3]}},{8{lanes[2]}},{8{lanes[1]}},{8{lanes[0]}}};
			else if (console_ctl) readback = field == 0 ? {30'd0,mode} : {16'd0,field == 1 ? cursor : style};
			else if (features) readback = 32'd8;
			else if (size_page) readback = 32'd1 << RAM_BITS;
			else if (disk_page) readback = disk_q;
			else if (text_page) readback = text_q;
			else if (timer_page) begin
				case (field)
					0: readback = period[address[4]];
					1: readback = remaining[address[4]];
					default: readback[0] = pending[address[4]];
				endcase
			end else case (field)
				0: readback[5:0] = count;
				1: readback = front;
				default: readback = dropped;
			endcase
		end
	end
endmodule
