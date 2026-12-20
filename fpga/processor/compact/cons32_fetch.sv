// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_fetch #(parameter bit PIPELINE=0, parameter integer RAM_BITS=24) (
	input logic defer_event, abort_native, user_mode, entering, leave, root_write,
	input wire [31:0] head_pa, tail_pa,
	input wire [2:0] head_status, tail_status,
	output wire [31:0] front,
	output wire need_head, need_tail,
	output wire [2:0] fetch_reason,
	input logic clk, reset, set_npc, dispatch, discard_operand, sleep, interrupt_pending,
	input logic [31:0] new_npc, bus_addr, bus_rdata,
	input logic [127:0] refill_data,
	input logic [3:0] refill_mask,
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
	// Predictions change the physical fill address only. Until resolution
	// NPC stays sequential, including the return PC pushed by CALL.
	logic tracking;
	logic [31:0] predicted;
	assign front=tracking ? predicted : npc;
	wire [15:0] slot = front[1] ? first[31:16] : first[15:0];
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
			8'h0e, 8'h0f, 8'h10: decoded_operand = front + 2 + (signed_byte << 1);
			8'h30: decoded_operand = {22'b0,immediate,2'b0};
			8'h32, 8'h33, 8'h34: decoded_operand = -({22'b0,immediate,2'b0} + 4);
			8'h2d, 8'h39, 8'h3a, 8'h49, 8'h4a: decoded_operand = {24'b0,immediate};
			default: begin
				has_operand = 0;
				decoded_operand = 0;
			end
		endcase
		if (wide) decoded_operand = front[1] ? second : {second[15:0],first[31:16]};
	end

	// All indexed instructions use the register-file check, including wide operands.
	wire [7:0] dispatch_opcode;
	assign dispatch_index = {2'b0,dispatch_opcode};
	wire [31:0] aligned_npc = {front[31:2],2'b0};
	wire [2:0] watched = {1'b0,queued} + {2'b0,fetching};
	// A four-byte write can overlap the watched aligned word only
	// from that word or from a non-aligned address in its predecessor.
	// Keep the general interval check for hosts that submit other lengths.
	function automatic logic hits(input logic [31:0] addr, len, word_addr);
		if (len == 16 && addr[3:0] == 0) return addr[31:4] == word_addr[31:4];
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
	wire [31:0] guess;
	wire resolve=tracking && (set_npc || dispatch) && !abort_native;
	wire [31:0] sequential=front+(wide ? 6 : 2);
	// History survives privilege changes and clears with the address space. It
	// stays advisory: resolution compares every predicted head with dispatch_pc.
	generate if (PIPELINE) begin : prediction
		cons32_predict predictor (
			.clk,.reset(reset || root_write),.pc(front),.opcode,.wide,.target(decoded_operand),.resolve,
			.resolved_pc(ir_address),.resolved_opcode(ir),.resolved_wide(native_length==6),
			.taken(set_npc),.clear_stack(abort_native || take_irq || sleep || bad_slot),.next_pc(guess));
	end else assign guess=sequential; endgenerate
	wire branch=opcode==8'h0e || opcode==8'h0f || opcode==8'h10 ||
		opcode==8'h11 || opcode==8'h2e || opcode==8'h51;
	wire speculate=PIPELINE && admitted && branch;
	wire redirect=speculate && guess!=sequential && !guess[0] && (user_mode || guess[31:RAM_BITS]==0);
	always_ff @(posedge clk) begin
		if (reset || abort_native || sleep || leave || entering) tracking<=0;
		else if (speculate) begin
			tracking<=1;
			predicted<=redirect ? guess : sequential;
		end else if (resolve) tracking<=0;
	end
	wire correction=tracking ? (resolve && dispatch_pc!=front) || abort_native : set_npc;
	// A cached word may be invalidated even with no outstanding fill.
	wire invalidate = entering || correction || sleep ||
		((PIPELINE || watched != 0) && overlaps(user_mode ? {head_pa[31:2],2'b0} : aligned_npc)) ||
		((PIPELINE || watched > 1) && overlaps(user_mode ? tail_pa : aligned_npc + 4));
	assign dispatch_pc = set_npc ? new_npc : npc;
	assign flush=invalidate || redirect;
	// A poisoned fetch may fault only at the architectural head. Never
	// issue a read to a device, even for a wide literal across a boundary.
	function automatic logic executable(input logic [31:0] addr);
		return !PIPELINE || user_mode || addr[31:RAM_BITS]==0 || addr[31:17]==15'h7fff;
	endfunction
	wire prohibited=!entering && !executable(dispatch_pc);
	wire has_head = !invalidate && queued != 0;
	assign take_irq = dispatch && !entering && !defer_event &&
		interrupt_pending && (dispatch_pc[0] || prohibited || has_head);
	wire check_head = dispatch && !interrupt_pending && has_head && !dispatch_pc[0];
	assign bad_slot = !defer_event && check_head && !first_error &&
		(opcode > 8'hfd || (!has_operand && (wide || immediate != 0)));
	wire blocked_tail=check_head && wide && !bad_slot && !first_error && !executable(aligned_npc+4);
	// Trusted handlers alone may change interrupt state, trap vectors,
	// arena bounds, privilege or address-space controls.
	wire restricted=user_mode && (opcode==0 || (opcode>=8'h35 && opcode<=8'h3a) ||
		opcode==8'h3c || opcode==8'h3d || opcode==8'h45 || opcode==8'h51);
	wire complete_slot = check_head && !bad_slot && (!wide || queued == 2);
	always_comb begin
		dispatch_fault = 0;
		if (defer_event) dispatch_fault = 0;
		else if (dispatch && !take_irq && (dispatch_pc[0] || prohibited || blocked_tail || (check_head && first_error)))
			dispatch_fault = 7;
		else if (complete_slot && wide && second_error) dispatch_fault = 7;
		else if (complete_slot && restricted) dispatch_fault = 7;
		else if (complete_slot && entry_missing) dispatch_fault = 4;
	end
	wire defer_head=defer_event && (restricted || first_error || (wide && second_error) || entry_missing ||
		opcode>8'hfd || (!has_operand && (wide || immediate!=0)));
	assign admitted = complete_slot && !defer_head && dispatch_fault == 0;
	wire [1:0] consumed = admitted ? {1'b0,front[1]} + {1'b0,wide} : 0;

	wire tail_fault=blocked_tail || (complete_slot && wide && !first_error && second_error);
	assign fault_addr=tail_fault ? aligned_npc + 4 : dispatch_pc;
	assign fetch_reason=first_error ? (head_status>1 ? head_status : 3'd5) :
		tail_fault ? (tail_status>1 ? tail_status : 3'd5) : restricted ? 3'd6 : 3'd3;
	wire [1:0] next_queued = flush ? 0 : queued + {1'b0,arriving} - consumed;
	wire [31:0] next_npc = redirect ? guess : admitted ? sequential :
		tracking && !resolve && !abort_native ? front : dispatch_pc;
	generate if (PIPELINE) begin : cached
		wire [1:0] cached_count;
		wire head_bad, tail_bad;
		assign first_error=head_status>1 || (head_status==0 && head_bad);
		assign second_error=tail_status>1 || (tail_status==0 && tail_bad);
		assign queued=head_status==1 ? 0 : first_error ? 1 : cached_count==0 ? 0 :
			tail_status==1 ? 1 : second_error ? 2 : cached_count;
		cons32_icache #(.RAM_BITS(RAM_BITS)) cache (
			.clk,.reset,.flush(flush || leave),.arriving,.bus_error,.front(head_pa),.tail(tail_pa),
			.next_npc,.bus_addr,.refill_data,.refill_mask,.admitted,.wide,
			.snoop,.snoop_addr,.external_write,.external_addr,.external_length,
			.first,.second,.dispatch_opcode,.first_error(head_bad),.second_error(tail_bad),.queued(cached_count));
		// The cache reads the predicted pair even while the data bus is busy.
		// A miss competes for the bus only until the required word arrives.
		wire seeking=native_mode && !flush && !arriving && !fetching && !front[0] && !(user_mode && abort_native);
		assign need_head=seeking && queued==0;
		assign need_tail=seeking && queued==1 && wide && !first_error;
		assign request_addr=need_tail ? tail_pa : {head_pa[31:2],2'b0};
		assign request=((need_head && head_status==0) || (need_tail && tail_status==0)) &&
			executable(request_addr);
	end else begin : stream
		assign dispatch_opcode=opcode;
		assign {need_head,need_tail}=0;
		wire [31:0] fill_addr={next_npc[31:2],2'b0} + {28'b0,next_queued,2'b0};
		assign request = (native_mode || set_npc) && !next_npc[0] && next_queued < 2 &&
			executable(fill_addr);
		assign request_addr = fill_addr;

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
	end endgenerate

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
			end
			if (admitted) begin
				npc <= sequential;
				ir <= opcode;
				ir_address <= front;
				native_length <= wide ? 6 : 2;
				native_count <= native_count + 1'b1;
				operand <= decoded_operand;
				operand_valid <= has_operand;
			end
		end
	end
endmodule
