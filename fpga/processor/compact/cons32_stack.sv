// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_stack (
	input logic clk, reset, retire, space_write, operand_valid, issue, abandon,
	input logic fill_done, spill_done, own_needed, own_store,
	input logic [31:0] bus_rdata, bus_addr, bus_wdata, mem_addr,
	input logic [3:0] bus_lanes,
	input logic [2:0] mem,
	input logic [1:0] operation, l_sel,
	input logic [4:0] m_sel,
	input logic [7:0] dest, a_addr,
	input logic [31:0] operand, value,
	output logic [31:0] deep_value, tos, nos, dsp, rsp, ds_limit, ds_base, rs_limit, rs_base,
	output logic [6:0] buffered,
	output logic [2:0] stack_vector,
	output logic bad_depth, stack_ready, start_fill, start_spill, start_own,
	output logic [31:0] stack_addr, stack_data
);
	localparam [7:0] TOS=16, NOS=17, DSP=19, RSP=20, RPUSH=21, DS_LIMIT=22, DS_BASE=23, RS_LIMIT=24, RS_BASE=25;
	wire push = operation == 1;
	wire [1:0] pops = operation == 2 ? 1 : operation == 3 ? 2 : 0;
	wire writes_top = space_write && dest == TOS;
	wire writes_second = space_write && dest == NOS;
	wire writes_deep = space_write && dest == 30;
	wire exchange = space_write && dest == 31;
	wire deep = writes_deep || exchange || l_sel == 3;
	wire operand_depth = a_addr == 255;
	wire [5:0] depth = operand_depth ? operand[5:0] : a_addr[5:0];
	wire [5:0] head = dsp[7:2];
	// Address and circular index are views of one stack pointer.
	wire [31:0] dsp_delta = push ? 32'hfffffffc : {28'd0,pops,2'b0};
	wire [31:0] new_dsp = dsp + dsp_delta;
	wire [5:0] new_head = new_dsp[7:2];
	wire [31:0] logical_count = (ds_base - dsp) >> 2;
	wire discard = space_write && (dest == DSP || dest == DS_BASE);

	logic snoop_pending;
	logic [5:0] pending_slot;
	logic [31:0] pending_data;
	wire [31:0] second_word, indexed_word, pop_word, bus_slot_data;
	logic [31:0] top;
	wire [5:0] indexed_slot = head + depth;
	assign tos = buffered != 0 ? top : 0;
	assign nos = buffered > 1 ? second_word : 0;
	assign deep_value = depth == 0 ? tos : indexed_word;

	wire [6:0] read_need = (l_sel == 2 || m_sel == 20) ? 2 : (l_sel == 1 || m_sel == 19) ? 1 : 0;
	wire [6:0] deep_need = deep ? {1'b0,depth} + 1'b1 : 0;
	wire [6:0] used = read_need > {5'b0,pops} ? read_need : {5'b0,pops};
	wire [6:0] needed = deep_need > used ? deep_need : used;
	wire [6:0] write_need = (writes_second ? 7'd2 : {6'b0,writes_top}) + {5'b0,pops} -
		{6'b0,(writes_top || writes_second) && push};
	wire [6:0] required = write_need > needed ? write_need : needed;
	wire [6:0] above_write = writes_second && !push ? {5'b0,pops} + 7'd1 : 0;
	wire [6:0] resident_need = above_write > needed ? above_write : needed;
	assign stack_vector = logical_count < {25'b0,required} ? 1 : push && dsp == ds_limit ? 2 :
		m_sel == 26 && rsp == rs_base ? 3 : space_write && dest == RPUSH && rsp == rs_limit ? 4 : 0;
	assign bad_depth = deep && operand_depth && (!operand_valid || operand > 62);

	// The completed transfer changes occupancy before arbitration. The MIR may retire
	// using those operands on the following edge.
	wire [6:0] settled = buffered + {6'b0,fill_done} - {6'b0,spill_done};
	wire spill_full = push && settled == 64;
	assign stack_ready = settled >= resident_need && !spill_full;
	logic wb_active, wb_done;
	logic [5:0] wb_floor;
	wire [31:0] aligned_addr = {mem_addr[31:2],2'b0};
	wire [31:0] overlap_depth = dsp[31:2] == aligned_addr[31:2] ? 0 : (aligned_addr - dsp) >> 2;
	wire check_alias = issue && !wb_active && stack_ready && mem != 0 && !fill_done && !wb_done;
	wire alias_hit = check_alias && overlap_depth < {25'b0,settled};
	assign start_spill = issue && (wb_active || (!stack_ready && spill_full) || alias_hit);
	assign start_fill = issue && !start_spill && settled < resident_need;
	assign start_own = issue && own_needed && stack_ready && !start_spill && !fill_done && !spill_done;
	wire [6:0] transfer_depth = start_spill ? settled - 1'b1 : settled;
	assign stack_addr = dsp + {23'b0,transfer_depth,2'b0};
	// A store response and a spill request use this read port on different edges.
	wire [5:0] bus_slot = own_store ? bus_addr[7:2] : stack_addr[7:2];
	assign stack_data = transfer_depth == 0 ? tos : bus_slot_data;

	always_ff @(posedge clk) begin
		if (reset || retire || abandon) begin
			wb_active <= 0;
			wb_done <= 0;
			wb_floor <= 0;
		end else if (check_alias || (issue && wb_active)) begin
			if (check_alias) wb_floor <= overlap_depth[5:0];
			wb_active <= (alias_hit || wb_active) &&
				transfer_depth[5:0] != (wb_active ? wb_floor : overlap_depth[5:0]);
			wb_done <= !start_spill || transfer_depth[5:0] == (wb_active ? wb_floor : overlap_depth[5:0]);
		end
	end

	wire [6:0] moved = buffered - dsp_delta[8:2];
	wire [6:0] placed = writes_second && moved < 2 ? 2 : writes_top && moved == 0 ? 1 : moved;
	wire [31:0] offset = bus_addr - new_dsp;
	wire snoop = own_store && !discard && offset[1:0] == 0 && (offset >> 2) < {25'b0,placed};
	wire [5:0] snoop_slot = bus_addr[7:2];
	wire [31:0] mask = {{8{bus_lanes[3]}},{8{bus_lanes[2]}},{8{bus_lanes[1]}},{8{bus_lanes[0]}}};
	logic write_slot;
	logic [5:0] write_addr;
	logic [31:0] write_data;
	always_comb begin
		write_slot = 1;
		write_addr = indexed_slot;
		write_data = value;
		if (push) begin
			write_addr = head;
			write_data = writes_second ? value : tos;
		end else if (writes_second) write_addr = new_head + 6'd1;
		else if (exchange) write_data = tos;
		else if (!writes_deep) write_slot = 0;
	end

	// A store can update a second slot on the same edge as a stack write. Forward
	// the coherent word immediately, then drain it on the next free write edge.
	// Each new store has a separate bus-issue edge with no retiring stack write or fill.
	wire fill_slot = fill_done && buffered != 0;
	wire normal_write = fill_slot || (retire && write_slot);
	wire [5:0] normal_addr = fill_slot ? head + buffered[5:0] : write_addr;
	wire [5:0] ram_addr = normal_write ? normal_addr : pending_slot;
	wire [31:0] normal_data = fill_slot ? bus_rdata : write_data;
	wire [31:0] ram_data = normal_write ? normal_data : pending_data;
	wire [31:0] snoop_old = write_slot && write_addr == snoop_slot ? write_data : bus_slot_data;

	wire write_enable = !reset && (normal_write || snoop_pending);
	cons32_stack_ram second_port (
		.clk, .write_enable, .write_addr(ram_addr), .write_data(ram_data), .snoop_pending, .pending_slot, .pending_data,
		.read_addr(head + 6'd1), .read_data(second_word)
	);
	cons32_stack_ram indexed_port (
		.clk, .write_enable, .write_addr(ram_addr), .write_data(ram_data), .snoop_pending, .pending_slot, .pending_data,
		.read_addr(indexed_slot), .read_data(indexed_word)
	);
	cons32_stack_ram pop_port (
		.clk, .write_enable, .write_addr(ram_addr), .write_data(ram_data), .snoop_pending, .pending_slot, .pending_data,
		.read_addr(new_head), .read_data(pop_word)
	);
	cons32_stack_ram bus_port (
		.clk, .write_enable, .write_addr(ram_addr), .write_data(ram_data), .snoop_pending, .pending_slot, .pending_data,
		.read_addr(bus_slot), .read_data(bus_slot_data)
	);

	always_ff @(posedge clk) begin
		if (reset) snoop_pending <= 0;
		else if (snoop && offset != 0) begin
			snoop_pending <= 1;
			pending_slot <= snoop_slot;
			pending_data <= (snoop_old & ~mask) | (bus_wdata & mask);
		end else if (!normal_write || normal_addr == pending_slot) snoop_pending <= 0;
	end

	wire [31:0] moved_top = writes_top || exchange || (writes_deep && indexed_slot == new_head) ? value :
		push ? 0 : pops != 0 ? pop_word : top;
	always_ff @(posedge clk) begin
		if (reset) begin
			top <= 0;
			buffered <= 0;
			dsp <= 0;
			rsp <= 0;
			ds_limit <= 0;
			ds_base <= 0;
			rs_limit <= 0;
			rs_base <= 0;
		end else if (retire) begin
			buffered <= discard ? 0 : placed;
			dsp <= space_write && dest == DSP ? value : new_dsp;
			top <= snoop && offset == 0 ? (moved_top & ~mask) | (bus_wdata & mask) : moved_top;
			if (m_sel == 26) rsp <= rsp + 4;
			if (space_write) begin
				case (dest)
					RSP: rsp <= value;
					RPUSH: rsp <= rsp - 4;
					DS_LIMIT: ds_limit <= value;
					DS_BASE: ds_base <= value;
					RS_LIMIT: rs_limit <= value;
					RS_BASE: rs_base <= value;
					default: ;
				endcase
			end
		end else begin
			buffered <= settled;
			if (fill_done && buffered == 0) top <= bus_rdata;
		end
	end
endmodule
