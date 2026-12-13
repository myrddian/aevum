// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
package cons32_list_actions;
	import cons32_list_abi::*;
	function automatic job_t start_job(input config_t cfg, input logic system_job);
		job_t j;
		j = '0;
		j.state = ACCEPTED;
		j.phase = PAIR0;
		if (system_job) begin
			j.state = cfg.authority == 4 ? WAITING : RUNNING;
			j.phase = cfg.authority == 4 ? DISK_WAIT : COPY_READ;
			j.desc0 = cfg.data_base;
			j.desc1 = cfg.authority == 4 ? 32'hf0054000 : cfg.target;
			j.desc2 = cfg.data_bytes >> 2;
		end
		return j;
	endfunction
	function automatic job_t decode(input job_t j, input config_t cfg);
		job_t t;
		logic [27:0] arg;
		logic [31:0] addr;
		t = j;
		arg = j.instruction[27:0];
		addr = {4'hf,arg};
		if (j.phase == PAIR0 && j.pc >= cfg.list_count) return terminal(j,FAILED,INVALID,0);
		if (j.phase != DECODE) return j;
		if (!pair_valid(j.instruction,j.operand,cfg,j.pc)) return terminal(j,FAILED,INVALID,0);
		case (j.instruction[31:28])
			0: t = terminal(j,DONE,0,0);
			1: if (!voice_address(cfg,addr)) t = terminal(j,FAILED,RANGE_ERR,addr);
			2: begin
				t.state = WAITING;
				t.phase = ADJ0;
			end
			3,4: begin
				t.desc_index = 0;
				t.phase = DESCRIPTOR;
				if (j.instruction[31:28] == 3) t.progress = 0;
			end
			5: begin
				t = next_pair(j,j.pc+1'b1);
				t.events = t.events | (24'd1 << arg[3:0]);
			end
			6: begin
				if (j.remaining != 0 && j.loop_pc != j.pc) return terminal(j,FAILED,INVALID,0);
				t.remaining = (j.remaining == 0 ? arg[15:0] : j.remaining) - 1'b1;
				t.loop_pc = t.remaining == 0 ? 0 : {3'd0,j.pc};
				t = next_pair(t,t.remaining == 0 ? j.pc+1'b1 : j.operand[12:0]);
			end
			7: t = j.remaining != 0 ? terminal(j,FAILED,INVALID,0) : next_pair(j,j.operand[12:0]);
			default: t = terminal(j,FAILED,INVALID,0);
		endcase
		return t;
	endfunction
	function automatic job_t descriptor_end(input job_t j, input config_t cfg, input logic [31:0] last,
	                                        input logic stream_busy);
		job_t t;
		logic [31:0] bytes;
		t = j;
		if (j.instruction[31:28] != 4) begin
			if (j.desc2 == 0 || j.desc2 > 262144 || last > 1) return terminal(j,FAILED,INVALID,0);
			return terminal(j,FAILED,RANGE_ERR,j.desc1);
		end
		if (last != 0 || j.desc1 < 64 || j.desc1 > 65536 || (j.desc1 & (j.desc1-1)) != 0 ||
		    j.desc2 > j.desc1) return terminal(j,FAILED,INVALID,0);
		bytes = j.desc1 << 2;
		if (!cfg.authority[0] || j.desc0[1:0] != 0 || j.desc0 < cfg.data_base ||
		    bytes > cfg.data_bytes || j.desc0-cfg.data_base > cfg.data_bytes-bytes)
			return terminal(j,FAILED,RANGE_ERR,j.desc0);
		if (stream_busy) return terminal(j,FAILED,BUSY_ERR,0);
		t.phase = STREAM_READ;
		t.state = BOUND;
		t.final_word = j.desc2;
		t.events = t.events | 24'h080000;
		return t;
	endfunction
	function automatic job_t complete(input job_t j, input config_t cfg, input logic [31:0] value,
	                                  input logic stream_busy);
		job_t t;
		t = j;
		case (j.phase)
			PAIR0: begin
				t.instruction = value;
				t.phase = PAIR1;
				t.state = RUNNING;
			end
			PAIR1: begin
				t.operand = value;
				t.phase = DECODE;
			end
			ADJ0: begin
				t.adj = value;
				t.phase = ADJ1;
			end
			ADJ1: begin
				t.adj_value = value;
				t.phase = WAIT_PHASE;
			end
			DECODE: t = next_pair(j,j.pc+1'b1);
			TIMED: t = next_pair(j,j.pc+2'd2);
			DESCRIPTOR: begin
				case (j.desc_index)
					0: t.desc0 = value;
					1: t.desc1 = value;
					2: t.desc2 = value;
					3: t = descriptor_end(j,cfg,value,stream_busy);
				endcase
				t.desc_index = j.desc_index + 1'b1;
			end
			COPY_READ: begin
				t.copy_word = value;
				t.phase = COPY_WRITE;
			end
			COPY_WRITE: begin
				t.progress = j.progress + 1'b1;
				t.phase = COPY_READ;
				if (t.progress == j.desc2) begin
					t.pc = 1;
					t = terminal(t,DONE,0,0);
				end
			end
			STREAM_READ: begin
				t.head = j.head + 1'b1;
				if (j.tail-j.head == j.desc1/2) t.events = t.events | 24'h200000;
			end
			default: ;
		endcase
		return t;
	endfunction
	function automatic request_t request(input job_t j, input config_t cfg,
	                                     input logic [8:0] occupancy, input logic eligible);
		request_t r;
		r = '0;
		r.valid = active(j);
		case (j.phase)
			PAIR0,PAIR1,ADJ0,ADJ1: begin
				r.address = cfg.list_base + {16'd0,j.pc,3'd0};
				if (j.phase == PAIR1 || j.phase == ADJ1) r.address = r.address+4;
				if (j.phase == ADJ0 || j.phase == ADJ1) r.address = r.address+8;
				r.valid = r.valid && j.pc < cfg.list_count;
			end
			DECODE,TIMED: begin
				r.address = {4'hf,j.phase == TIMED ? j.adj[27:0] : j.instruction[27:0]};
				r.data = j.phase == TIMED ? j.adj_value : j.operand;
				r.write_op = 1;
				r.priority_level = j.phase == TIMED ? 3 : {1'b0,j.urgent};
				r.valid = r.valid && (j.phase == TIMED ? eligible : j.instruction[31:28] == 1) &&
				          voice_address(cfg,r.address);
			end
			DESCRIPTOR: r.address = cfg.desc_base + {j.instruction[27:0],4'd0} + {28'd0,j.desc_index,2'd0};
			COPY_READ,COPY_WRITE: begin
				r.write_op = j.phase == COPY_WRITE;
				r.address = (r.write_op == (cfg.authority == 4) ? j.desc0 : j.desc1) + (j.progress << 2);
				r.data = r.write_op ? j.copy_word : 0;
			end
			STREAM_READ: begin
				r.valid = j.head != j.tail && occupancy < 256;
				r.address = j.desc0 + ((j.head & (j.desc1 - 1)) << 2);
				r.priority_level = occupancy < 64 ? 2 : occupancy < 128 ? 1 : 0;
			end
			default: r.valid = 0;
		endcase
		return r;
	endfunction
endpackage
