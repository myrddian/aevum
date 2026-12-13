// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
package cons32_list_abi;
	typedef struct packed {
		logic [31:0] list_base, list_count, desc_base, desc_count, data_base, data_bytes;
		logic [31:0] authority, graphics_base, graphics_bytes, target;
	} config_t;
	localparam [3:0] IDLE=0, ACCEPTED=1, RUNNING=2, WAITING=3, ARMED=4, BOUND=5,
	                 PRIMING=6, PLAYING=7, DRAINING=8, DONE=9, CANCELLED=10, FAILED=11;
	localparam [3:0] IDLE_PHASE=0, PAIR0=1, PAIR1=2, DECODE=3, ADJ0=4, ADJ1=5, WAIT_PHASE=6,
	                 DESCRIPTOR=7, COPY_READ=8, COPY_WRITE=9, STREAM_READ=10, TIMED=11, DISK_WAIT=12;
	localparam [2:0] INVALID=1, RANGE_ERR=2, ENDPOINT=3, LATE=4, OVERLAP=5, BUSY_ERR=6;
	typedef struct packed {
		logic [3:0] state, phase;
		logic [2:0] error_code;
		logic [23:0] events;
		logic [31:0] error_addr;
		logic [12:0] pc;
		logic [15:0] loop_pc, remaining;
		logic [31:0] instruction, operand, adj, adj_value, copy_word, progress;
		logic [31:0] desc0, desc1, desc2;
		logic [1:0] desc_index;
		logic urgent, sealed;
		logic [31:0] head, tail, final_word;
	} job_t;
	typedef struct packed {
		logic valid, write_op;
		logic [1:0] priority_level;
		logic [31:0] address, data;
	} request_t;
	function automatic logic active(input job_t j);
		return j.state >= ACCEPTED && j.state <= DRAINING;
	endfunction
	function automatic logic within_ram(input logic [31:0] base, bytes, ram_bytes);
		if (bytes == 0) return base == 0;
		return base[1:0] == 0 && bytes <= ram_bytes && base <= ram_bytes - bytes;
	endfunction
	function automatic logic overlaps(input logic [31:0] a, a_size, b, b_size);
		return a_size != 0 && b_size != 0 && a < b+b_size && b < a+a_size;
	endfunction
	function automatic logic aliases_commands(input config_t a, b);
		return overlaps(a.data_base,a.data_bytes,b.list_base,b.list_count << 3) ||
		       overlaps(a.data_base,a.data_bytes,b.desc_base,b.desc_count << 4);
	endfunction
	// A text row spans five 32-byte groups. Decode the thirty legal starts without a divider.
	function automatic logic text_row(input logic [31:0] address);
		logic [31:0] offset;
		offset = address - 32'hf0057000;
		if (offset >= 4800 || offset[4:0] != 0) return 0;
		case (offset[12:5])
			0,5,10,15,20,25,30,35,40,45,50,55,60,65,70,
			75,80,85,90,95,100,105,110,115,120,125,130,135,140,145: return 1;
			default: return 0;
		endcase
	endfunction
	function automatic logic valid_config(input config_t c, input logic [31:0] memory_bytes, input logic system_job);
		logic [31:0] list_bytes, desc_bytes;
		list_bytes = c.list_count << 3;
		desc_bytes = c.desc_count << 4;
		if (c.graphics_base != 0 || c.graphics_bytes != 0 || !within_ram(c.data_base,c.data_bytes,memory_bytes))
			return 0;
		if (system_job) begin
			if (c.list_base != 0 || c.list_count != 0 || c.desc_base != 0 || c.desc_count != 0) return 0;
			if (c.authority == 4) return c.data_bytes == 512 && c.target < 65536;
			return c.authority == 8 && c.data_bytes == 160 && text_row(c.target);
		end
		return c.list_count != 0 && c.list_count <= 4096 && c.desc_count <= 256 && c.target == 0 &&
		       c.data_bytes <= 1048576 && c.data_bytes[1:0] == 0 &&
		       (c.authority & ~32'h0000ff01) == 0 && (c.authority[0] || c.authority == 0) &&
		       within_ram(c.list_base,list_bytes,memory_bytes) && within_ram(c.desc_base,desc_bytes,memory_bytes) &&
		       !overlaps(c.list_base,list_bytes,c.desc_base,desc_bytes) && !aliases_commands(c,c);
	endfunction
	function automatic job_t terminal(input job_t j, input logic [3:0] state,
	                                  input logic [2:0] reason, input logic [31:0] address);
		job_t t;
		t = '0;
		t.state = state;
		t.pc = j.pc;
		t.progress = j.progress;
		t.error_code = reason;
		t.error_addr = address;
		t.events = j.events | (state == DONE ? 24'h010000 : state == FAILED ? 24'h020000 : 24'h040000);
		return t;
	endfunction
	function automatic job_t next_pair(input job_t j, input logic [12:0] pc);
		job_t t;
		t = j;
		t.pc = pc;
		t.state = RUNNING;
		t.phase = PAIR0;
		t.urgent = 0;
		return t;
	endfunction
	function automatic logic voice_address(input config_t c, input logic [31:0] address);
		return c.authority[0] && (|(c.authority[15:8] & (8'd1 << address[8:6]))) &&
		       address[31:9] == (32'hf005b400 >> 9) && address[5:2] <= 7 && address[1:0] == 0;
	endfunction
	function automatic logic voice_value(input logic [2:0] regno, input logic [31:0] value);
		case (regno)
			0: return value <= 'hffffff;
			1: return value <= 'hfff;
			7: return value <= 1;
			default: return value <= 255;
		endcase
	endfunction
	function automatic logic pair_valid(input logic [31:0] first, value, input config_t c, input logic [12:0] pc);
		logic [27:0] arg;
		arg=first[27:0];
		case (first[31:28])
			0: return arg == 0 && value == 0;
			1: return arg[1:0] == 0;
			2: return (arg <= 1 || ((arg == 2 || arg == 3) && value == 0) ||
			           (arg == 4 && value <= 256) || arg == 5 || arg == 6) && pc+1 < c.list_count;
			3,4: return arg < c.desc_count && value == 0;
			5: return arg < 16 && value == 0;
			6: return arg != 0 && arg <= 65535 && value < pc;
			7: return arg == 0 && value < c.list_count;
			default: return 0;
		endcase
	endfunction
endpackage
