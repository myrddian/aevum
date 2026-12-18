// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

localparam logic [3:0] ENC=1, TARGET=2, NEST=3, CAP=4, DESC=5, BOUNDS=6, TRANSFER=7, STATE=9;
localparam logic [7:0] STOP=0,JUMP=1,CALL=2,RET=3,LOOP=4,ENDL=5,SKIPZ=6,
	SURF=16,PROG=17,UNI=18,UNIL=19,ROWTAB=20,RTAB=21,VTAB=22,VPAL=23,
	DRAW=32,DRAWD=33,BANDS=34,ENDB=35,FENCE=64;
function automatic logic [2:0] argc(input logic [7:0] op);
	case (op)
		UNI,UNIL,ROWTAB,BANDS: argc=1;
		DRAW: argc=2;
		STOP,JUMP,CALL,RET,LOOP,ENDL,SKIPZ,SURF,PROG,RTAB,VTAB,VPAL,DRAWD,ENDB,
		48,49,50,51,52,53,54,55,FENCE: argc=0;
		default: argc=4;
	endcase
endfunction
function automatic logic fetch_ok(input logic [31:0] f);
	case (f[31:28])
		0: fetch_ok = ~|f[27:0];
		1: fetch_ok = f[24:23] != 3 && f[19:17] <= 4 && ~|f[10:0] &&
			(f[24:23] == 2 || ~|f[16:11]);
		2: fetch_ok = !f[24] && ~|f[16:0];
		3: fetch_ok = !f[24] && ~|f[19:0];
		4: fetch_ok = ~|f[24:0];
		default: fetch_ok = 0;
	endcase
endfunction
function automatic logic alu_ok(input logic [31:0] w);
	logic [5:0] op;
	logic operands;
	begin
		op=w[31:26];
		operands = w[19] ? ~|w[18:16] : ~|w[15:0];
		case (op)
			0: alu_ok = ~|w[25:0];
			13,14,15,16: alu_ok = ~|w[25:23] && operands;
			18: alu_ok = w[19] && operands && w[15:0] <= 3;
			19,20: alu_ok = w[19] && operands && ~|w[22:20] && (op == 19 || w[15:0] <= 27);
			21,22: alu_ok = ~|w[22:0];
			23,26: alu_ok = ~|w[25:23] && ~|w[19:0];
			default: alu_ok = op <= 17 && operands;
		endcase
	end
endfunction
function automatic logic pair_ok(input logic [31:0] f, a);
	logic [5:0] op;
	logic [5:0] allow;
	begin
		op = a[31:26];
		allow[5] = |f[31:28];
		allow[4:3] = {2{f[31:28] == 1 && f[24:23] == 2}};
		allow[2] = op != 0 && op <= 22 && !(op >= 13 && op <= 16);
		allow[1] = (op != 0 && op <= 18) || op == 23 || op == 26;
		allow[0] = op != 0 && op <= 17 && !a[19];
		case (op)
			24: pair_ok = !f && !(|a[25:8]);
			25: pair_ok = !f && !(|a[25:0]);
			default: pair_ok = fetch_ok(f & ~32'h7e0) && alu_ok(a) && !(|(f[10:5] & ~allow));
		endcase
	end
endfunction

function automatic logic [31:0] initial_u(input logic [4:0] n);
	initial_u = n == 18 || n == 21 ? 32'h10000 : 0;
endfunction
function automatic logic side_ok(input logic [15:0] v);
	side_ok = v >= 1 && v <= 4096;
endfunction
function automatic logic signed [17:0] sext(input logic [15:0] v);
	sext = $signed({{2{v[15]}},v});
endfunction
function automatic logic [12:0] byte_count(input logic [12:0] w,input logic [2:0] fmt);
	byte_count = fmt == 0 ? (w + 13'd7)>>3 : fmt == 2 ? (w + 13'd1)>>1 : w;
endfunction
