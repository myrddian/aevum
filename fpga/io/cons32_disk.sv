// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// CONS-32 asynchronous block commands, backed by one MiSTer WIDE mounted-image slot.
module cons32_disk (
	input logic clk, clk_mem, reset, advance, selected, list_start,
	input logic [31:0] list_target,
	output wire idle, read_done, read_failed,
	input logic [1:0] cmd,
	input logic [9:0] offset,
	input logic [3:0] lanes,
	input logic [31:0] data,
	output logic [31:0] q,
	output logic [2:0] refusal,
	output wire irq_event,
	input logic mount, readonly_image,
	input logic [63:0] image_bytes,
	output wire [31:0] sd_lba,
	output wire sd_rd, sd_wr,
	input logic ack, buffer_wr,
	input logic [7:0] buffer_addr,
	input logic [15:0] buffer_data,
	output wire [15:0] buffer_q
);
	localparam [2:0] IDLE=0, BUSY=1, COMPLETE=2, INVALID=3, IO_ERROR=4;
	localparam [1:0] FREE=0, REQUEST=1, TRANSFER=2, REPLY=3;
	logic [2:0] status;
	logic [1:0] host_state = FREE;
	logic [31:0] lba, issued_lba;
	logic [16:0] image_sectors = 0;
	logic readonly_latched = 0, writing, abandoned, failed;
	logic [8:0] received;
	wire sector = !offset[9];
	wire [1:0] regno = offset[3:2];
	wire write_op = cmd == 2;
	always_comb begin
		refusal = 0;
		if (!sector && lanes != 15) refusal = 2;
		else if (!sector && ((write_op && (regno == 1 || regno == 3)) || (!write_op && regno == 2)))
			refusal = 1;
		else if (!sector && write_op && regno == 2 && data > 2) refusal = 3;
		else if (status == BUSY && (sector || write_op)) refusal = 4;
	end
	wire write_reg = selected && advance && cmd == 2 && refusal == 0;
	wire issue = write_reg && !sector && regno == 2 && data != 0;
	wire invalid_lba = |lba[31:16];
	wire new_command = list_start || (issue && !invalid_lba);
	logic waiting;
	logic command_write;
	wire launch = waiting && host_state == FREE && !ack && !mount && !reset;
	wire finish = advance && status == BUSY && host_state == REPLY && !abandoned;
	wire bad_reply = failed || mount;
	assign idle = status == IDLE;
	assign read_done = finish && !bad_reply;
	assign read_failed = finish && bad_reply;
	assign irq_event = (issue && invalid_lba) || finish;
	assign sd_lba = issued_lba;
	assign sd_rd = host_state == REQUEST && !writing;
	assign sd_wr = host_state == REQUEST && writing;
	wire receive = !reset && !abandoned && !writing && buffer_wr && ack &&
	               (host_state == REQUEST || host_state == TRANSFER);
	wire [31:0] sector_q;
	cons32_sector_buffer buffer (.clk, .clk_mem, .reset, .publish(finish && !bad_reply && !writing),
		.host_write(receive), .host_sending(writing && host_state != FREE),
		.cpu_write(write_reg && sector), .host_addr(buffer_addr), .host_data(buffer_data),
		.cpu_addr(offset[8:2]), .lanes, .cpu_data(data), .cpu_q(sector_q), .host_q(buffer_q));
	always_comb begin
		if (sector) q = sector_q;
		else case (regno)
			0: q = lba;
			1: q = {29'd0,status};
			3: q = 65536;
			default: q = 0;
		endcase
	end
	always_ff @(posedge clk) begin
		if (mount) begin
			image_sectors <= image_bytes >= 64'h2000000 ? 17'd65536 : image_bytes[25:9];
			readonly_latched <= readonly_image;
		end
		if (reset) begin
			lba <= 0;
			status <= IDLE;
			waiting <= 0;
		end else begin
			if (launch) waiting <= 0;
			if (write_reg && !sector && regno == 0) lba <= data;
			if (list_start) begin
				lba <= list_target;
				status <= BUSY;
			end else if (issue) status <= invalid_lba ? INVALID : BUSY;
			else if (write_reg && !sector && regno == 2) status <= IDLE;
			else if (finish) status <= bad_reply ? IO_ERROR : COMPLETE;
			if (new_command) begin
				waiting <= 1;
				command_write <= !list_start && data == 2;
			end
		end
	end
	// A guest reset abandons the transaction but drains an outstanding host acknowledgement.
	always_ff @(posedge clk) begin
		if (reset) abandoned <= 1;
		if (mount && host_state != FREE) failed <= 1;
		if (receive) begin
			if (received == {1'b0,buffer_addr}) received <= received + 1'b1;
			else failed <= 1;
		end
		case (host_state)
			FREE: if (launch) begin
				issued_lba <= lba;
				writing <= command_write;
				abandoned <= 0;
				received <= 0;
				failed <= lba >= {15'd0,image_sectors} || (readonly_latched && command_write);
				host_state <= lba >= {15'd0,image_sectors} || (readonly_latched && command_write) ? REPLY : REQUEST;
			end
			REQUEST: if (ack) host_state <= TRANSFER;
			else if (mount) host_state <= REPLY;
			TRANSFER: if (!ack) begin
				if (!writing && received != 256) failed <= 1;
				host_state <= REPLY;
			end
			REPLY: if (abandoned || reset || finish) host_state <= FREE;
		endcase
	end
endmodule
