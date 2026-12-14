// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

module cp_transfer (
	input logic clk, reset, start,
	input logic [2:0] op,
	input logic load, load_s, load_d,
	input logic [3:0] number,
	input logic [31:0] q,
	input logic [47:0] pages,
	input logic front,
	output logic [4:0] slot_s, slot_d,
	output logic done, omit,
	output logic [3:0] error,
	output logic [2:0] src, dst,
	output logic source_used,
	input logic [2:0] beat,
	output logic [31:0] word_out
);
	typedef struct packed {
		logic [23:0] base;
		logic [12:0] width, height;
		logic [31:0] stride;
		logic valid, managed;
		logic [2:0] space, role, fmt;
	} operand_t;
	operand_t s, d;
	logic [31:0] src_xy, dst_xy, size, line_end;
	logic [7:0] colour;
	logic [16:0] mode;
	logic reserved;
	wire expand = op == 6;
	wire line = op == 7;
	assign source_used = !line && op != 5;
	assign src = source_used ? s.space : 0;
	assign dst = d.space;
	wire equal_space = s.space == d.space && s.role == d.role;
	wire bad_size = line ? size != 0 : size[15:0] == 0 || size[15:0] > 4096 ||
		size[31:16] == 0 || size[31:16] > 4096;
	wire bad_desc = reserved || bad_size || slot_d == 0 || !d.valid ||
		(source_used ? slot_s == 0 || !s.valid : slot_s != 0 || |src_xy) ||
		(!line && |line_end) || (op < 3 && |mode[1:0]);
	wire bad_space = (source_used && s.managed) || (d.managed && op != 0) ||
		d.role >= 3 || (expand && s.fmt != 0) ||
		(op == 0 ? src != 0 || (dst != 1 && dst != 2) :
		 op == 1 ? src == 0 || dst != 0 :
		 op == 2 ? src == 0 || dst == 0 : src != 0 || dst != 0);

	function automatic operand_t field(input operand_t old, input logic [1:0] n, input logic [31:0] v);
		operand_t r;
		begin
			r = old;
			case (n)
				0: r.base = v[23:0];
				1: begin
					r.width = v[12:0];
					r.height = v[28:16];
				end
				2: r.stride = v;
				3: begin
					r.valid = v[31];
					r.managed = v[9];
					r.space = v[6:4];
					r.role = v[14:12];
					r.fmt = v[2:0];
				end
			endcase
			field = r;
		end
	endfunction

	always_ff @(posedge clk) begin
		if (load_s)
			s <= field(s,number[1:0],q);
		if (load_d)
			d <= field(d,number[1:0],q);
		if (load) case (number)
			0: begin
				slot_s <= q[4:0];
				reserved <= |q[31:5];
			end
			1: begin
				slot_d <= q[4:0];
				reserved <= reserved || |q[31:5];
			end
			2: src_xy <= q;
			3: dst_xy <= q;
			6: size <= q;
			7: begin
				colour <= q[7:0];
				reserved <= reserved || |q[31:8];
			end
			8: begin
				mode <= q[16:0];
				reserved <= reserved || |(q & ~32'h1ff03);
			end
			9: line_end <= q;
			default: reserved <= reserved || |q;
		endcase
	end

	function automatic logic [12:0] bytes(input operand_t item);
		bytes = item.fmt == 0 ? (item.width+13'd7)>>3 :
			item.fmt == 2 ? (item.width+13'd1)>>1 : item.width;
	endfunction
	function automatic logic [23:0] address(input operand_t item);
		logic p;
		begin
			p = front ^ (item.role == 1);
			address = item.base + (item.role == 0 ? 24'd0 : pages[p*24+:24]);
		end
	endfunction
	function automatic logic signed [17:0] coord(input logic [15:0] v);
		coord = $signed({{2{v[15]}},v});
	endfunction
	function automatic logic signed [17:0] min2(input logic signed [17:0] a,b);
		min2 = a < b ? a : b;
	endfunction
	logic signed [17:0] a,b,lo,hi,sa,da;
	logic [12:0] sw,dw,length;
	logic [12:0] width,height;
	logic [11:0] sx,dx,sy,dy;
	logic [23:0] sp,dp;
	logic [24:0] se,de,product;
	logic [3:0] step;
	logic empty;
	wire vertical = step >= 4;
	wire [13:0] bit_count = {1'b0,width} + {11'b0,sx[2:0]} + 14'd7;
	wire [12:0] source_bytes = expand ? {2'd0,bit_count[13:3]} : width;
	wire overlap = equal_space && {1'b0,sp} < de && {1'b0,dp} < se;
	wire reverse = source_used && !expand && equal_space && d.stride == s.stride && dp > sp;
	wire [11:0] factor = step == 7 ? sy : step == 8 ? dy : height[11:0]-1'b1;
	wire [23:0] pitch = step == 7 || step == 9 ? s.stride[23:0] : d.stride[23:0];

	always_ff @(posedge clk) begin
		done <= 0;
		if (reset)
			step <= 0;
		else case (step)
			0: if (start) begin
				error <= bad_desc ? 5 : bad_space ? 7 : 0;
				empty <= 0;
				step <= 1;
			end
			1,4: begin
				a <= coord(vertical ? src_xy[31:16] : src_xy[15:0]);
				b <= coord(vertical ? dst_xy[31:16] : dst_xy[15:0]);
				sw <= vertical ? s.height : expand ? s.width : bytes(s);
				dw <= vertical ? d.height : bytes(d);
				length <= vertical ? size[28:16] : size[12:0];
				step <= step + 1'b1;
			end
			2,5: begin
				lo <= -min2(0,min2(a,b));
				hi <= min2($signed({5'd0,length}),min2($signed({5'd0,dw})-b,
					source_used ? $signed({5'd0,sw})-a : 18'sd4096));
				step <= step + 1'b1;
			end
			3,6: begin
				if (lo >= hi)
					empty <= 1;
				step <= step + 1'b1;
			end
			7,8,9,10,11: step <= step + 1'b1;
			default: begin
				if (error == 0 && !empty && source_used && overlap && (expand || s.stride != d.stride))
					error <= 7;
				omit <= d.managed || (!line && empty);
				done <= 1;
				step <= 0;
			end
		endcase
	end
	wire signed [17:0] extent = hi-lo;
	always_comb begin
		sa = a + lo;
		da = b + lo;
	end
	always_ff @(posedge clk) begin
		product <= factor * pitch;
		case (step)
			3: begin
				width <= line ? bytes(d) : extent[12:0];
				sx <= sa[11:0];
				dx <= line ? 0 : da[11:0];
			end
			6: begin
				height <= line ? d.height : extent[12:0];
				sy <= sa[11:0];
				dy <= line ? 0 : da[11:0];
			end
			7: begin
				sp <= address(s) + (expand ? {15'd0,sx[11:3]} : {12'd0,sx});
				dp <= address(d) + {12'd0,dx};
			end
			8: sp <= sp + product[23:0];
			9: dp <= dp + product[23:0];
			10: se <= {1'b0,sp} + product + {12'd0,source_bytes};
			11: de <= {1'b0,dp} + product + {12'd0,width};
			default: ;
		endcase
	end
	always_comb case (beat)
		0: word_out = {reverse,expand ? sx[2:0] : 3'd0,mode[16:8],colour,mode[1:0],dst,src,op};
		1: word_out = line ? dst_xy : source_used ? {8'd0,sp} : 0;
		2: word_out = {8'd0,dp};
		3: word_out = line ? line_end : !source_used || height == 1 ? 0 : s.stride;
		4: word_out = height == 1 ? 0 : d.stride;
		default: word_out = {8'd0,height[11:0]-1'b1,width[11:0]-1'b1};
	endcase
endmodule
