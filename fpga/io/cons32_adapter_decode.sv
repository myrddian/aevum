// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// The command tick of peripherals v15: the outcome of a CDB on its target, checked in the order
// of the specification's Commands section. Combinational; the adapter commits it on the tick.
module cons32_adapter_decode #(parameter integer DISKS=10) (
	input logic [3:0] target,
	input logic [95:0] cdb,
	input logic attention, readonly, sense_valid,
	input logic [31:0] capacity,
	input logic [3:0] sense_target, sense_key,
	input logic [7:0] sense_asc,
	// A respond with no bytes ends GOOD at once: TEST UNIT READY and a transfer of no blocks. A
	// transfer starts at LBA value and moves count blocks.
	output logic timeout, check, respond, transfer, consume_attention, clear_sense,
	output logic [3:0] key,
	output logic [7:0] asc,
	output logic [1:0] kind,
	output logic [5:0] count,
	output logic [24:0] residue,
	output logic [31:0] value
);
	localparam [7:0] TEST=8'h00, SENSE=8'h03, INQUIRY=8'h12, CAPACITY=8'h25, READ=8'h28, WRITE=8'h2a;
	localparam [1:0] INQUIRY_DATA=0, SENSE_DATA=1, CAPACITY_DATA=2;
	// CDB byte n is bits 8n+7 to 8n; fields are big-endian.
	wire [7:0] opcode = cdb[7:0];
	wire [7:0] allocation = cdb[39:32];
	wire [15:0] blocks = {cdb[63:56],cdb[71:64]};
	wire [31:0] first = {cdb[23:16],cdb[31:24],cdb[39:32],cdb[47:40]};
	wire moves = opcode == READ || opcode == WRITE;
	wire known = moves || opcode == TEST || opcode == SENSE || opcode == INQUIRY || opcode == CAPACITY;
	wire [24:0] requested = moves ? {blocks,9'd0} : 0;
	wire [32:0] past = {1'b0,first} + blocks;
	wire own_sense = sense_valid && sense_target == target;
	wire [7:0] inquiry_count = allocation < 36 ? allocation : 8'd36;
	wire [7:0] sense_count = allocation < 18 ? allocation : 8'd18;
	always_comb begin
		{timeout,check,respond,transfer,consume_attention,clear_sense} = 0;
		{key,asc,kind,count,residue,value} = 0;
		if (target >= DISKS) timeout = 1;
		else if (!known) {check,key,asc} = {1'b1,4'h5,8'h20};
		else if (opcode == INQUIRY) begin
			{respond,kind,count} = {1'b1,INQUIRY_DATA,inquiry_count[5:0]};
			residue = 25'(allocation - inquiry_count);
		end else if (opcode == SENSE) begin
			{respond,kind,count} = {1'b1,SENSE_DATA,sense_count[5:0]};
			residue = 25'(allocation - sense_count);
			if (own_sense) {clear_sense,value} = {1'b1,20'd0,sense_asc,sense_key};
			else if (attention) {consume_attention,value} = {1'b1,32'h286};
		end else if (attention) {consume_attention,check,key,asc,residue} = {2'b11,4'h6,8'h28,requested};
		else if (capacity == 0) {check,key,asc,residue} = {1'b1,4'h2,8'h3a,requested};
		else if (opcode == TEST) respond = 1;
		else if (opcode == CAPACITY) {respond,kind,count,value} = {1'b1,CAPACITY_DATA,6'd8,capacity - 32'd1};
		else if (blocks > 32) {check,key,asc,residue} = {1'b1,4'h5,8'h24,requested};
		else if (blocks == 0) respond = 1;
		else if (past > {1'b0,capacity}) {check,key,asc,residue} = {1'b1,4'h5,8'h21,requested};
		else if (opcode == WRITE && readonly) {check,key,asc,residue} = {1'b1,4'h7,8'h27,requested};
		else {transfer,count,residue,value} = {1'b1,blocks[5:0],requested,first};
	end
endmodule
