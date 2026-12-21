// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// The I/O adapter of peripherals v15 (spec/devices/mmio-v15.md): its registers, the sense latch,
// the unit attentions and the block sequence of READ(10) and WRITE(10). Every disk slot is an
// hps_io disk, so each block step is a host transfer in cons32_disk_host. The disk page decodes
// the refusals and passes only accepted writes as put.
module cons32_adapter #(parameter integer DISKS=10) (
	input logic clk, reset, advance, put,
	input logic [3:0] regno,
	input logic [31:0] data,
	output logic [31:0] q,
	output logic [2:0] state,
	output logic [3:0] active,
	input logic [DISKS-1:0] mount,
	input logic loaded, readonly,
	input logic [31:0] capacity,
	// The host reply to the current block step.
	input logic host_done, host_failed,
	output wire step, accept,
	output logic writing,
	output logic [31:0] lba,
	output wire reply_write,
	output wire [6:0] reply_addr,
	output wire [3:0] reply_lanes,
	output wire [31:0] reply_data,
	output wire irq_event
);
	localparam [2:0] IDLE=0, BUSY=1, DONE=2, TIMEOUT=3, DATA=4;
	localparam [3:0] TARGET=4, CDB0=5, CDB2=7, ISSUE=8, STATE=9, STATUS=10, RESIDUE=11;
	logic [3:0] target;
	logic [95:0] cdb;
	logic check_status, due, stepping, sense_valid;
	logic [24:0] residue;
	logic [3:0] sense_target, sense_key;
	logic [7:0] sense_asc;
	logic [5:0] blocks;
	logic [DISKS-1:0] attention = 0;
	wire timeout, check, respond, transfer, consume_attention, clear_sense;
	wire [3:0] key;
	wire [7:0] asc;
	wire [1:0] kind;
	wire [5:0] count;
	wire [24:0] outcome_residue;
	wire [31:0] value;
	wire listed = active < DISKS;
	cons32_adapter_decode #(.DISKS(DISKS)) decode (.target(active), .cdb,
		.attention(listed && attention[active]), .readonly, .sense_valid, .capacity, .sense_target,
		.sense_key, .sense_asc, .timeout, .check, .respond, .transfer, .consume_attention,
		.clear_sense, .key, .asc, .kind, .count, .residue(outcome_residue), .value);
	wire tick = due && advance;
	wire [1:0] order = data[1:0];
	wire issue = put && regno == ISSUE;
	wire reply_done;
	cons32_adapter_reply reply (.clk, .reset, .advance, .start(tick && respond && count != 0),
		.kind, .count, .value(lba), .done(reply_done), .write(reply_write), .addr(reply_addr),
		.lanes(reply_lanes), .word(reply_data));
	assign accept = advance && stepping && host_done;
	assign step = (tick && transfer) || (issue && order == 2);
	wire medium_error = accept && host_failed;
	wire last_block = accept && !host_failed && blocks == 1;
	wire more_blocks = accept && !host_failed && blocks != 1;
	wire ends_now = tick && (timeout || check || (respond && count == 0));
	assign irq_event = ends_now || reply_done || accept;
	always_comb case (regno)
		TARGET: q = {28'd0,target};
		CDB0, CDB0 + 1, CDB2: q = cdb[32*(regno-CDB0) +: 32];
		STATE: q = {29'd0,state};
		STATUS: q = {30'd0,check_status,1'b0};
		RESIDUE: q = {7'd0,residue};
		default: q = 0;
	endcase
	// TARGET, the CDB words and ISSUE, as the disk page accepted them.
	always_ff @(posedge clk)
		if (reset) begin
			target <= 0;
			cdb <= 0;
		end else if (put && regno == TARGET) target <= data[3:0];
		else if (put && regno >= CDB0 && regno <= CDB2) cdb[32*(regno-CDB0) +: 32] <= data;
	// STATE, SCSI_STATUS and RESIDUE.
	always_ff @(posedge clk)
		if (reset) begin
			state <= IDLE;
			check_status <= 0;
			residue <= 0;
		end else if (issue) begin
			state <= order == 3 ? IDLE : BUSY;
			if (order == 1) residue <= 0;
		end else if (tick) begin
			state <= timeout ? TIMEOUT : (check || (respond && count == 0)) ? DONE : BUSY;
			if (!timeout) residue <= outcome_residue;
			if (check || respond) check_status <= check;
		end else if (reply_done || last_block || medium_error) begin
			state <= DONE;
			check_status <= medium_error;
			if (last_block) residue <= 0;
		end else if (more_blocks) begin
			state <= DATA;
			residue <= 25'({blocks - 1'b1,9'd0});
		end
	// The command's target, its transfer and the block step under way.
	always_ff @(posedge clk) begin
		if (reset) begin
			due <= 0;
			stepping <= 0;
			active <= 0;
		end else begin
			if (issue && order == 1) due <= 1;
			else if (tick) due <= 0;
			if (step) stepping <= 1;
			else if (accept) stepping <= 0;
			if (issue && order == 1) active <= target;
		end
		if (issue && order == 2) lba <= lba + 1'b1;
		else if (tick) lba <= value;
		if (tick && transfer) begin
			blocks <= count;
			writing <= cdb[7:0] == 8'h2a;
		end else if (more_blocks) blocks <= blocks - 1'b1;
	end
	// The sense latch and the unit attention a mount latches. Reset keeps the attentions.
	always_ff @(posedge clk) begin
		if (reset) sense_valid <= 0;
		else if ((tick && check) || medium_error) begin
			sense_valid <= 1;
			sense_target <= active;
			sense_key <= medium_error ? 4'h3 : key;
			sense_asc <= medium_error ? (writing ? 8'h0c : 8'h11) : asc;
		end else if (tick && clear_sense) sense_valid <= 0;
		for (int i=0; i<DISKS; i++)
			if (mount[i]) attention[i] <= loaded;
			else if (tick && consume_attention && active == i) attention[i] <= 0;
	end
endmodule
