// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_fetch (
	input logic clk, reset, set_npc, dispatch, discard_operand, sleep, interrupt_pending,
	input logic [31:0] new_npc, bus_rdata,
	input logic arriving, bus_error, entry_missing, fetching, snoop,
	input logic [31:0] snoop_addr, snoop_length,
	input logic external_write,
	input logic [31:0] external_addr, external_length,
	output logic request, native_mode, operand_valid, admitted, bad_slot, take_irq, flush,
	output logic [3:0] dispatch_fault,
	output logic [9:0] dispatch_index,
	output logic [31:0] request_addr, npc, ir_address, operand, fault_addr, dispatch_pc,
	output logic [2:0] native_length,
	output logic [7:0] ir,
	output logic [1:0] queued,
	output logic [63:0] native_count
);
	logic [31:0] first, second;
	logic first_error, second_error;
	wire [15:0] slot = npc[1] ? first[31:16] : first[15:0];
	wire [7:0] immediate = slot[15:8];
	wire wide = slot[7:0] == 8'hfe;
	wire [7:0] opcode = wide ? immediate : slot[7:0];
	wire [31:0] signed_byte = {{24{immediate[7]}},immediate};
	logic [31:0] decoded_operand;
	logic has_operand;
	always_comb begin
		has_operand = 1;
		case (opcode)
			8'h01: decoded_operand = signed_byte;
			8'h0e, 8'h0f, 8'h10: decoded_operand = npc + 2 + (signed_byte << 1);
			8'h30: decoded_operand = {22'b0,immediate,2'b0};
			8'h32, 8'h33, 8'h34: decoded_operand = -({22'b0,immediate,2'b0} + 4);
			8'h2d, 8'h39, 8'h3a, 8'h49, 8'h4a: decoded_operand = {24'b0,immediate};
			default: begin
				has_operand = 0;
				decoded_operand = 0;
			end
		endcase
		if (wide) decoded_operand = npc[1] ? second : {second[15:0],first[31:16]};
	end

	wire deep_op = opcode == 8'h2d || opcode == 8'h49 || opcode == 8'h4a;
	assign dispatch_index = {deep_op && decoded_operand > 62,1'b0,opcode};
	wire [31:0] aligned_npc = {npc[31:2],2'b0};
	wire [2:0] watched = {1'b0,queued} + {2'b0,fetching};
	// A four-byte write can overlap the watched aligned word only
	// from that word or from a non-aligned address in its predecessor.
	// Keep the general interval check for hosts that submit other lengths.
	function automatic logic hits(input logic [31:0] addr, len, word_addr);
		if (len == 4)
			return addr[31:2] == word_addr[31:2] ||
				(|addr[1:0] && word_addr != 0 && addr[31:2] == word_addr[31:2] - 30'd1);
		return len != 0 && {1'b0,addr} < {1'b0,word_addr} + 33'd4 &&
		       {1'b0,word_addr} < {1'b0,addr} + {1'b0,len};
	endfunction
	function automatic logic overlaps(input logic [31:0] word_addr);
		return (external_write && hits(external_addr,external_length,word_addr)) ||
		       (snoop && hits(snoop_addr,snoop_length,word_addr));
	endfunction
	assign flush = set_npc || sleep || (watched != 0 && overlaps(aligned_npc)) ||
		(watched > 1 && overlaps(aligned_npc + 4));
	assign dispatch_pc = set_npc ? new_npc : npc;
	wire has_head = !flush && queued != 0;
	assign take_irq = dispatch && interrupt_pending && (dispatch_pc[0] || has_head);
	wire check_head = dispatch && !take_irq && has_head && !dispatch_pc[0];
	assign bad_slot = check_head && !first_error &&
		(opcode > 8'hfd || (!has_operand && (wide || immediate != 0)));
	wire complete_slot = check_head && !bad_slot && (!wide || queued == 2);
	always_comb begin
		dispatch_fault = 0;
		if (dispatch && !take_irq && (dispatch_pc[0] || (check_head && first_error)))
			dispatch_fault = 7;
		else if (complete_slot && wide && second_error) dispatch_fault = 7;
		else if (complete_slot && entry_missing) dispatch_fault = 4;
	end
	assign admitted = complete_slot && dispatch_fault == 0;
	wire [1:0] consumed = admitted ? {1'b0,npc[1]} + {1'b0,wide} : 0;

	assign fault_addr = complete_slot && wide && !first_error && second_error ? aligned_npc + 4 : dispatch_pc;
	wire [1:0] next_queued = flush ? 0 : queued + {1'b0,arriving} - consumed;
	wire [31:0] next_npc = admitted ? npc + (wide ? 6 : 2) : dispatch_pc;
	assign request = (native_mode || set_npc) && !next_npc[0] && next_queued < 2;
	assign request_addr = {next_npc[31:2],2'b0} + {28'b0,next_queued,2'b0};

	always_ff @(posedge clk) begin
		if (reset || flush) begin
			queued <= 0;
		end else begin
			queued <= next_queued;
			if (consumed != 0) begin
				first <= arriving ? bus_rdata : second;
				first_error <= arriving ? bus_error : second_error;
			end else if (arriving && queued == 0) begin
				first <= bus_rdata;
				first_error <= bus_error;
			end
			if (arriving && queued == 1 && consumed == 0) begin
				second <= bus_rdata;
				second_error <= bus_error;
			end
		end
	end

	always_ff @(posedge clk) begin
		if (reset) begin
			native_mode <= 0;
			npc <= 0;
			ir <= 0;
			ir_address <= 0;
			native_count <= 0;
			native_length <= 0;
			operand <= 0;
			operand_valid <= 0;
		end else begin
			if (discard_operand || dispatch) begin
				operand <= 0;
				operand_valid <= 0;
			end
			if (set_npc) begin
				npc <= new_npc;
				native_mode <= 1;
			end else if (admitted) begin
				npc <= npc + (wide ? 6 : 2);
				ir <= opcode;
				ir_address <= npc;
				native_length <= wide ? 6 : 2;
				native_count <= native_count + 1'b1;
				operand <= decoded_operand;
				operand_valid <= has_operand;
			end
		end
	end
endmodule
