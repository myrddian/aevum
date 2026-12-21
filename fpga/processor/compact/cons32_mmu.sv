// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Two 16-entry TLBs and one physical page walker. See split/mmu.md.
module cons32_mmu #(parameter integer RAM_BITS=24) (
	input wire clk, reset, root_write, ctrl_write, enter, leave,
	input wire [31:0] control_value, front, data_va,
	input wire need_head, need_tail, redirect, data_access, storing,
	input wire walk_accept, walk_done, walk_error,
	input wire [31:0] walk_data,
	output logic user_mode, enabled,
	output logic [31:0] root,
	output wire [31:0] head_pa, tail_pa, data_pa,
	output wire [2:0] head_status, tail_status, data_status,
	output wire walk_request,
	output logic [31:0] walk_addr
);
	localparam [2:0] OK=0, MISS=1, ABSENT=2, DENIED=3, RANGE=4, BUS=5;
	localparam [1:0] IDLE=0, OFFER=1, WAITING=2, DRAIN=3;
	localparam integer FRAME=RAM_BITS-12;
	// Cache both successful and rejected translations. Permissions for
	// data reads and writes are checked separately on each lookup.
	typedef struct packed {
		logic [15:0] tag;
		logic [FRAME-1:0] frame;
		logic writable;
		logic [2:0] status;
	} mapping;
	mapping code[16], data[16];
	logic [15:0] ivalid, dvalid;
	logic [1:0] state;
	logic leaf, for_data;
	logic [19:0] vpn;
	wire [31:0] following={front[31:2],2'b0}+4;
	mapping head, tail, item;
	assign head=code[front[15:12]];
	assign tail=code[following[15:12]];
	assign item=data[data_va[15:12]];

	function automatic [2:0] status(input [31:0] va, input mapping m, input valid, wr);
		if (!user_mode) return OK;
		if (va[31:12]==0) return ABSENT;
		if (root[11:0]!=0 || (root >> RAM_BITS)!=0) return RANGE;
		if (!valid || m.tag!=va[31:16]) return MISS;
		if (m.status!=OK) return m.status;
		return wr && !m.writable ? DENIED : OK;
	endfunction
	function automatic [31:0] physical(input [31:0] va, input mapping m);
		return user_mode ? {{(32-RAM_BITS){1'b0}},m.frame,va[11:0]} : va;
	endfunction
	assign head_status=status(front,head,ivalid[front[15:12]],0);
	assign tail_status=status(following,tail,ivalid[following[15:12]],0);
	assign data_status=status(data_va,item,dvalid[data_va[15:12]],storing);
	assign head_pa=physical(front,head);
	assign tail_pa=physical(following,tail);
	assign data_pa=physical(data_va,item);

	wire dmiss=data_access && data_status==MISS;
	wire imiss=need_head && head_status==MISS;
	wire tmiss=need_tail && tail_status==MISS;
	wire [31:0] selected=dmiss ? data_va : imiss ? front : following;
	// Only user lookups miss, so every entry holds a user translation and
	// both privileges may keep them. A change of privilege drops the walk.
	wire flush_ctrl=ctrl_write && (control_value[1] || !control_value[0]);
	wire forget=!user_mode && (root_write || flush_ctrl);
	wire cancel=leave || forget || (!user_mode && enter);
	wire cancel_code=redirect && !for_data && (state==OFFER || state==WAITING);
	assign walk_request=state==OFFER && !cancel && !cancel_code;
	wire [2:0] result=walk_error ? BUS : !walk_data[0] ? ABSENT :
		(walk_data >> RAM_BITS)!=0 ? RANGE :
		(!leaf && |walk_data[11:1]) ? DENIED :
		leaf && (|walk_data[11:4] || !walk_data[1] || &walk_data[3:2] ||
			(!for_data && !walk_data[3])) ? DENIED : OK;
	wire [3:0] index=vpn[3:0];
	mapping filled;
	assign filled={vpn[19:4],walk_data[RAM_BITS-1:12],walk_data[2],result};

	always_ff @(posedge clk) begin
		if (reset) begin
			user_mode<=0;
			root<=0;
			enabled<=0;
		end else if (leave) user_mode<=0;
		else if (!user_mode) begin
			if (root_write) root<=control_value;
			if (ctrl_write) enabled<=control_value[0];
			else if (enter && enabled) user_mode<=1;
		end
	end
	always_ff @(posedge clk) begin
		if (reset || cancel) begin
			if (reset || forget) begin
				ivalid<=0;
				dvalid<=0;
			end
			state<=!reset && (state==WAITING || state==DRAIN) && !walk_done ? DRAIN : IDLE;
		end else if (cancel_code) begin
			state<=state==WAITING && !walk_done ? DRAIN : IDLE;
		end else case (state)
			IDLE: if (dmiss || (!redirect && (imiss || tmiss))) begin
				vpn<=selected[31:12];
				for_data<=dmiss;
				leaf<=0;
				walk_addr<={root[31:12],selected[31:22],2'b00};
				state<=OFFER;
			end
			OFFER: if (walk_accept) state<=WAITING;
			WAITING: if (walk_done) begin
				if (!leaf && result==OK) begin
					leaf<=1;
					walk_addr<={walk_data[31:12],vpn[9:0],2'b00};
					state<=OFFER;
				end else begin
					state<=IDLE;
					if (for_data) begin
						dvalid[index]<=1;
						data[index]<=filled;
					end else begin
						ivalid[index]<=1;
						code[index]<=filled;
					end
				end
			end
			DRAIN: if (walk_done) state<=IDLE;
		endcase
	end
endmodule
