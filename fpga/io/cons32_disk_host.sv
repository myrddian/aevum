// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// One block at a time between the sector buffer and an hps_io disk, for the v9 controller or a
// block step of the adapter. The requester holds slot, LBA and direction until it accepts the
// reply. A guest reset abandons the transfer but drains an outstanding host acknowledgement.
module cons32_disk_host #(parameter integer DISKS=10) (
	input logic clk, reset,
	input logic start, write, accept,
	input logic [3:0] slot,
	input logic [31:0] lba, blocks,
	input logic readonly,
	input logic [DISKS-1:0] mount, ack,
	input logic buffer_wr,
	input logic [7:0] buffer_addr,
	output wire done, bad_reply, receive, sending,
	output wire [31:0] sd_lba,
	output wire [DISKS-1:0] sd_rd, sd_wr
);
	localparam [1:0] FREE=0, REQUEST=1, TRANSFER=2, REPLY=3;
	logic [1:0] host_state = FREE;
	logic [31:0] issued_lba;
	logic [3:0] issued_slot;
	logic waiting, writing, abandoned, failed;
	logic [8:0] received;
	wire acked = |ack;
	wire remounted = issued_slot < DISKS && mount[issued_slot];
	// The slot's medium may have changed since the command checked it.
	wire refuse = lba >= blocks || (readonly && write);
	wire launch = waiting && host_state == FREE && !acked && !(|mount) && !reset;
	wire [DISKS-1:0] selected = DISKS'(1) << issued_slot;
	assign done = host_state == REPLY && !abandoned;
	assign bad_reply = failed || remounted;
	assign sd_lba = issued_lba;
	assign sd_rd = host_state == REQUEST && !writing ? selected : '0;
	assign sd_wr = host_state == REQUEST && writing ? selected : '0;
	assign receive = !reset && !abandoned && !writing && buffer_wr && acked &&
	                 (host_state == REQUEST || host_state == TRANSFER);
	assign sending = writing && host_state != FREE;
	always_ff @(posedge clk)
		if (reset) waiting <= 0;
		else if (start) waiting <= 1;
		else if (launch) waiting <= 0;
	always_ff @(posedge clk) begin
		if (reset) abandoned <= 1;
		if (remounted && host_state != FREE) failed <= 1;
		if (receive) begin
			if (received == {1'b0,buffer_addr}) received <= received + 1'b1;
			else failed <= 1;
		end
		case (host_state)
			FREE: if (launch) begin
				issued_lba <= lba;
				issued_slot <= slot;
				writing <= write;
				abandoned <= 0;
				received <= 0;
				failed <= refuse;
				host_state <= refuse ? REPLY : REQUEST;
			end
			REQUEST: if (acked) host_state <= TRANSFER;
			else if (remounted) host_state <= REPLY;
			TRANSFER: if (!acked) begin
				if (!writing && received != 256) failed <= 1;
				host_state <= REPLY;
			end
			REPLY: if (abandoned || reset || accept) host_state <= FREE;
		endcase
	end
endmodule
