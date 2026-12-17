// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Arithmetic slice for the private 64-slot profile. The caller maps
// TOS/NOS and stack effects to slot IDs before presenting a request.
module cons32_split_exec #(parameter bit NATIVE=0) (
	input wire [6:0] live,
	input wire [31:0] tos, nos,
	input wire clk, reset, flush,
	input wire in_valid,
	output wire in_ready,
	input wire [4:0] op,
	input wire [5:0] lhs, rhs, dst,
	input wire [31:0] imm,
	output wire out_valid,
	input wire out_ready,
	output wire [5:0] out_dst,
	output wire [31:0] out_value,
	output wire [2:0] out_flags,
	output wire [3:0] out_fault,
	output wire empty
);
	typedef struct packed {
		logic [4:0] op;
		logic [5:0] lhs, rhs, dst;
		logic [31:0] imm;
	} request_t;
	request_t f, d;
	logic f_valid, d_valid;
	logic [31:0] regs[64];
	logic [63:0] initialized;
	logic [1:0] head, tail;
	logic [2:0] count;
	logic [3:0] newest, complete, fault;
	logic [5:0] dest[4];
	logic [31:0] result[4];
	logic [2:0] flags[4];
	logic blocked;
	wire cancel=reset || flush;
	assign empty=count==0 && (NATIVE || (!f_valid && !d_valid));
	wire queued_valid=!cancel && count!=0 && complete[head];
	wire retire=queued_valid && out_ready;
	wire clear=cancel || (retire && fault[head]);

	// Exactly one newest slot per destination. A later independent
	// overwrite can release consumers even while the old value is pending.
	function automatic logic [32:0] operand(input logic [5:0] id);
		if (NATIVE) begin
			if (live!=0 && id==live[5:0]-6'd1) operand={1'b1,tos};
			else if (live>=2 && id==live[5:0]-6'd2) operand={1'b1,nos};
			else operand=0;
		end else operand={1'b1,initialized[id] ? regs[id] : 32'd0};
		for (int i=0;i<4;i++)
			if (newest[i] && dest[i]==id)
				operand={complete[i],result[i]};
	endfunction
	wire [32:0] left=operand(d.lhs);
	wire [32:0] right=operand(d.rhs);
	wire [31:0] x=left[31:0];
	wire [31:0] y=d.op==1 ? d.imm : right[31:0];
	wire need_l=d.op!=1 && d.op!=12;
	wire need_r=d.op!=0 && d.op!=1 && d.op!=7;
	wire sources=(!need_l || left[32]) && (!need_r || right[32]);
	wire mul=d.op==11 || d.op==14 || d.op==15;
	wire divop=d.op[4:2]==4;
	wire div_busy, div_done, mul_done;
	wire [1:0] div_tag, mul_tag;
	wire [31:0] div_value, mul_value;
	wire zero_div=divop && y==0;
	wire room=count!=4 || retire;
	wire direct=NATIVE && count==0 && !mul && !divop;
	wire can_issue=room && sources && !blocked && !clear && (!divop || !div_busy);
	wire launch=d_valid && can_issue && !direct;
	wire advance_d=!d_valid || launch;
	generate if (NATIVE) begin : native_decode
		assign f_valid=0;
		assign d_valid=in_valid;
		assign d={op,lhs,rhs,dst,imm};
		assign in_ready=can_issue && (!direct || out_ready);
	end else begin : standalone_decode
		assign in_ready=!cancel && !blocked && (!f_valid || advance_d);

		always_ff @(posedge clk) begin
			if (clear) begin
				f_valid<=0;
				d_valid<=0;
			end else begin
				if (advance_d) begin
					d_valid<=f_valid;
					d<=f;
				end
				if (in_ready) begin
					f_valid<=in_valid;
					if (in_valid) f<={op,lhs,rhs,dst,imm};
				end
			end
		end
	end endgenerate

	wire [31:0] ordinary;
	wire [2:0] ordinary_flags;
	cons32_alu alu (.op(d.op[3:0]),.l(x),.m(y),.position(d.imm[4:0]),
		.width_minus_one(d.imm[9:5]),.value(ordinary),.flags(ordinary_flags));

	logic predicate;
	always_comb case (d.op)
		20: predicate=x==y;
		21: predicate=x<y;
		22: predicate=$signed(x)<$signed(y);
		23: predicate=$signed(x)>$signed(y);
		24: predicate=$signed(x)<=$signed(y);
		default: predicate=0;
	endcase
	wire [31:0] short_value=d.op[4] ? {31'd0,predicate} : ordinary;
	wire [2:0] short_flags=d.op[4] ? {2'd0,!predicate} : ordinary_flags;

	assign out_valid=queued_valid || (direct && d_valid && can_issue);
	assign out_dst=direct ? d.dst : dest[head];
	assign out_value=direct ? short_value : result[head];
	assign out_flags=direct ? short_flags : flags[head];
	assign out_fault=!direct && fault[head] ? 4'd9 : 4'd0;

	wire [1:0] mul_mode=d.op==11 ? 2'd0 : d.op==14 ? 2'd1 : 2'd2;
	cons32_split_mul multiplier (.clk,.clear,.start(launch && mul),.tag(tail),
		.mode(mul_mode),.x,.y,.done(mul_done),.result_tag(mul_tag),.value(mul_value));
	cons32_radix4 divider (.clk,.clear,.start(launch && divop && !zero_div),.tag(tail),
		.signed_mode(!d.op[1]),.modulo(d.op[0]),.x,.y,.busy(div_busy),
		.done(div_done),.result_tag(div_tag),.value(div_value));

	// Commit is the only write port on the architectural file. The
	// reserved destination of an unfinished operation cannot be recycled.
	always_ff @(posedge clk) begin
		if (reset) initialized<=0;
		else if (retire && !fault[head]) initialized[out_dst]<=1;
		if (clear) begin
			head<=0;
			tail<=0;
			count<=0;
			blocked<=0;
		end else begin
			if (retire) begin
				if (!NATIVE) regs[out_dst]<=out_value;
				head<=head+2'd1;
			end
			if (launch) begin
				tail<=tail+2'd1;
				if (zero_div) blocked<=1;
			end
			case ({launch,retire})
				2'b10: count<=count+3'd1;
				2'b01: count<=count-3'd1;
				default: ;
			endcase
		end
	end

	// Distinct slots can finish on the same edge, without arbitration
	// between a short operation and delayed multiply and divide results.
	genvar k;
	generate for (k=0;k<4;k++) begin : slot
		always_ff @(posedge clk) begin
			if (clear) begin
				newest[k]<=0;
				complete[k]<=0;
				fault[k]<=0;
			end else begin
				if ((retire && head==k) || (launch && d.dst==dest[k])) newest[k]<=0;
				if (launch && tail==k) begin
					newest[k]<=1;
					dest[k]<=d.dst;
					fault[k]<=zero_div;
					complete[k]<=(!mul && !divop) || zero_div;
					result[k]<=short_value;
					flags[k]<=short_flags;
				end else if (mul_done && mul_tag==k) begin
					complete[k]<=1;
					result[k]<=mul_value;
					flags[k]<={1'b0,mul_value[31],mul_value==0};
				end else if (div_done && div_tag==k) begin
					complete[k]<=1;
					result[k]<=div_value;
					flags[k]<={1'b0,div_value[31],div_value==0};
				end
			end
		end
	end endgenerate
endmodule
