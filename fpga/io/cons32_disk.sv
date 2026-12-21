// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// The block medium page: the v9 registers at F0054200, the I/O adapter of peripherals v15 at
// F0054210 and the 512-byte window they share. Every target is an hps_io disk slot, and the v9
// registers are the alias for target 0. The two controllers exclude each other by refusal, so the
// one host engine serves whichever is busy.
module cons32_disk #(parameter integer DISKS=10) (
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
	input logic [DISKS-1:0] mount,
	input logic readonly_image,
	input logic [63:0] image_bytes,
	output wire [31:0] sd_lba,
	output wire [DISKS-1:0] sd_rd, sd_wr,
	input logic [DISKS-1:0] ack,
	input logic buffer_wr,
	input logic [7:0] buffer_addr,
	input logic [15:0] buffer_data,
	output wire [15:0] buffer_q
);
	localparam [2:0] IDLE=0, BUSY=1, COMPLETE=2, INVALID=3, IO_ERROR=4;
	localparam [2:0] ADAPTER_BUSY=1, ADAPTER_DATA=4;
	logic [2:0] status;
	logic [31:0] lba;
	logic command_write;
	wire [2:0] adapter_state;
	wire sector = !offset[9];
	// 0-3 are the v9 LBA, STATUS, COMMAND and SECTORS; 4-11 the adapter, TARGET to RESIDUE.
	wire [3:0] regno = offset[5:2];
	wire write_op = cmd == 2;
	wire v9_busy = status == BUSY;
	wire adapter_busy = adapter_state == ADAPTER_BUSY;
	wire engaged = adapter_busy || adapter_state == ADAPTER_DATA;
	// The refusal table of peripherals v15, in the C model's order: width, direction, value, busy.
	wire direction = write_op ? regno == 1 || regno == 3 || regno >= 9 : regno == 2 || regno == 8;
	wire bad_issue = data == 0 || data > 3 || (data == 2 && adapter_state != ADAPTER_DATA);
	wire bad_value = write_op && ((regno == 2 && data > 2) || (regno == 4 && data > 15) ||
	                 (regno == 8 && bad_issue));
	wire held = sector ? v9_busy || adapter_busy :
	            regno == 8 ? adapter_busy || (data == 1 && (engaged || v9_busy)) :
	            regno >= 4 ? engaged : v9_busy || engaged;
	always_comb begin
		refusal = 0;
		if (!sector && lanes != 15) refusal = 2;
		else if (!sector && direction) refusal = 1;
		else if (!sector && bad_value) refusal = 3;
		else if ((sector || write_op) && held) refusal = 4;
	end
	wire put = selected && advance && write_op && refusal == 0;
	wire put_v9 = put && !sector && regno < 4;
	wire issue = put_v9 && regno == 2 && data != 0;
	wire invalid_lba = |lba[31:16];
	wire new_command = list_start || (issue && !invalid_lba);
	wire host_done, bad_reply, receive, sending, step, accept, adapter_writing, adapter_irq;
	wire loaded, slot_readonly;
	wire [3:0] active;
	wire [31:0] capacity, adapter_lba, adapter_q, sector_q;
	wire finish = advance && v9_busy && host_done;
	wire [3:0] slot = v9_busy ? 4'd0 : active;
	assign idle = status == IDLE && !engaged;
	assign read_done = finish && !bad_reply;
	assign read_failed = finish && bad_reply;
	assign irq_event = (issue && invalid_lba) || finish || adapter_irq;
	cons32_disk_slots #(.DISKS(DISKS)) slots (.clk, .mount, .readonly_image, .image_bytes, .slot,
		.loaded, .blocks(capacity), .readonly(slot_readonly));
	cons32_disk_host #(.DISKS(DISKS)) host (.clk, .reset, .start(new_command || step),
		.write(v9_busy ? command_write : adapter_writing), .accept(finish || accept), .slot,
		.lba(v9_busy ? lba : adapter_lba), .blocks(capacity), .readonly(slot_readonly), .mount, .ack,
		.buffer_wr, .buffer_addr, .done(host_done), .bad_reply, .receive, .sending, .sd_lba, .sd_rd, .sd_wr);
	wire reply_write;
	wire [6:0] reply_addr;
	wire [3:0] reply_lanes;
	wire [31:0] reply_data;
	cons32_adapter #(.DISKS(DISKS)) adapter (.clk, .reset, .advance, .put(put && !sector && regno >= 4),
		.regno, .data, .q(adapter_q), .state(adapter_state), .active, .mount, .loaded,
		.readonly(slot_readonly), .capacity, .host_done, .host_failed(bad_reply), .step, .accept,
		.writing(adapter_writing), .lba(adapter_lba), .reply_write, .reply_addr, .reply_lanes, .reply_data,
		.irq_event(adapter_irq));
	cons32_sector_buffer buffer (.clk, .clk_mem, .reset, .publish((finish || accept) && !bad_reply && !sending),
		.host_write(receive), .host_sending(sending), .cpu_write((put && sector) || reply_write),
		.host_addr(buffer_addr), .host_data(buffer_data), .cpu_addr(reply_write ? reply_addr : offset[8:2]),
		.lanes(reply_write ? reply_lanes : lanes), .cpu_data(reply_write ? reply_data : data), .cpu_q(sector_q),
		.host_q(buffer_q));
	always_comb begin
		if (sector) q = sector_q;
		else case (regno)
			0: q = lba;
			1: q = {29'd0,status};
			3: q = 65536;
			default: q = adapter_q;
		endcase
	end
	always_ff @(posedge clk)
		if (reset) begin
			lba <= 0;
			status <= IDLE;
		end else begin
			if (put_v9 && regno == 0) lba <= data;
			if (list_start) begin
				lba <= list_target;
				status <= BUSY;
			end else if (issue) status <= invalid_lba ? INVALID : BUSY;
			else if (put_v9 && regno == 2) status <= IDLE;
			else if (finish) status <= bad_reply ? IO_ERROR : COMPLETE;
			if (new_command) command_write <= !list_start && data == 2;
		end
endmodule
