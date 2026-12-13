// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_list_channel (
	input logic clk, reset, advance, put, sys_start, start, stop, seal, publish_tail, ack_events,
	input logic [4:0] regno,
	input logic [31:0] data, now_count, sample, bus_q, bus_addr,
	input logic frame, vblank, complete_beat, failed_beat, stream_busy, disk_done, disk_failed,
	input logic [17:0] sound_phase,
	input logic [8:0] fifo_count, next_count,
	input logic next_stream,
	input logic pcm_pop, pcm_miss, pcm_done, pcm_play, pcm_drain,
	input logic reservation_busy, cooldown_conflict,
	output cons32_list_abi::config_t cfg,
	output cons32_list_abi::request_t req,
	output logic [31:0] q,
	output wire running, events_next, stream, disk_claim, console_claim, opens_timer, closes_timer,
	output wire [31:0] timer_target,
	output wire timer_sample, bound_after, stream_final, stream_playable, can_publish, finite,
	output wire [31:0] capacity, head, tail, final_word,
	output wire [23:0] event_bits
);
	import cons32_list_abi::*;
	import cons32_list_actions::*;
	job_t job, after_bus, local_step, next_job;
	logic [31:0] generation;
	assign running = active(job);
	assign stream = job.phase == STREAM_READ;
	assign disk_claim = running && cfg.authority == 4;
	assign console_claim = running && cfg.authority == 8;
	assign event_bits = job.events;
	assign events_next = |next_job.events;
	assign capacity = stream ? job.desc1 : 0;
	assign head = job.head;
	assign tail = job.tail;
	assign final_word = job.final_word;
	assign finite = job.final_word != 0;
	assign can_publish = stream && job.state != DRAINING && !job.sealed;
	assign stream_final = after_bus.sealed && after_bus.head == after_bus.final_word;
	assign bound_after = after_bus.phase == STREAM_READ;
	assign stream_playable = after_bus.state >= PLAYING;
	always_ff @(posedge clk) begin
		if (reset) begin
			cfg <= '0;
			generation <= 0;
		end else if (advance) begin
			if (start || sys_start) generation <= generation == '1 ? 1 : generation+1'b1;
			if (put) case (regno)
				0: cfg.list_base <= data;
				1: cfg.list_count <= data;
				2: cfg.desc_base <= data;
				3: cfg.desc_count <= data;
				4: cfg.data_base <= data;
				5: cfg.data_bytes <= data;
				6: cfg.authority <= data;
				7: cfg.graphics_base <= data;
				8: cfg.graphics_bytes <= data;
				20: cfg.target <= data;
				default: ;
			endcase
		end
	end
	always @* begin
		case (regno)
			0: q = cfg.list_base;
			1: q = cfg.list_count;
			2: q = cfg.desc_base;
			3: q = cfg.desc_count;
			4: q = cfg.data_base;
			5: q = cfg.data_bytes;
			6: q = cfg.authority;
			7: q = cfg.graphics_base;
			8: q = cfg.graphics_bytes;
			10: q = {21'd0,job.error_code,4'd0,job.state};
			11: q = generation;
			12: q = {8'd0,job.events};
			14: q = {19'd0,job.pc};
			15: q = job.progress;
			16: q = job.error_addr;
			17: q = job.head;
			18: q = job.tail;
			19: q = capacity;
			20: q = cfg.target;
			default: q = 0;
		endcase
	end
	always @* begin
		after_bus = job;
		if (start || sys_start) after_bus = start_job(cfg,sys_start);
		else if (stop && running) after_bus = terminal(job,CANCELLED,0,0);
		else if (complete_beat) begin
			if (failed_beat) after_bus = terminal(job,FAILED,ENDPOINT,bus_addr);
			else after_bus = complete(job,cfg,bus_q,stream_busy);
		end else if (ack_events) after_bus.events = job.events & ~data[23:0];
		else if (publish_tail) begin
			after_bus.tail = data;
			if (job.final_word != 0 && data == job.final_word) after_bus.sealed = 1;
		end else if (seal) begin
			after_bus.sealed = 1;
			after_bus.final_word = job.tail;
		end
	end
	wire just_armed = complete_beat && job.phase == ADJ1 && after_bus.phase == WAIT_PHASE;
	wire [31:0] edge_count = now_count+1'b1;
	wire [31:0] sample_after = sample+{31'd0,frame};
	wire [17:0] phase_after = frame ? sound_phase-18'd159559 : sound_phase+18'd441;
	wire [31:0] distance = local_step.operand - (local_step.instruction[0] ? sample_after : edge_count);
	wire [31:0] prior_distance = local_step.operand - (local_step.instruction[0] ? sample : now_count);
	assign timer_sample = local_step.instruction[27:0] == 6;
	assign timer_target = local_step.operand;
	wire timed_late = timer_sample ? (local_step.operand == sample_after+1 && phase_after >= 18'd154708) : 0;
	wire soon = job.operand == sample+1 && sound_phase >= 18'd154267 && sound_phase < 18'd159118;
	wire timed_expired = job.instruction[27:0] == 6 ?
	                     job.operand == sample+1 && sound_phase >= 18'd159118 && sound_phase < 18'd159559 :
	                     edge_count-job.operand == 11;
	wire eligible = job.instruction[27:0] == 5 ? edge_count-job.operand < 11 : soon;
	request_t early_req, normal_req;
	always @* begin
		local_step = decode(after_bus,cfg);
		early_req = request(after_bus,cfg,fifo_count,eligible);
		normal_req = request(local_step,cfg,fifo_count,eligible);
		// A published tail is visible to arbitration on the following edge.
		if (early_req.priority_level != 0) req = early_req;
		else req = normal_req;
		if (after_bus.phase == STREAM_READ)
			req.valid = req.valid && stream && after_bus.head != job.tail &&
			            !(complete_beat && fifo_count == 255);
	end
	wire timing_arm = just_armed && local_step.instruction[27:0] >= 5;
	wire [31:0] adj_addr = {4'hf,local_step.adj[27:0]};
	function automatic job_t release_wait(input job_t j);
		job_t t;
		if (j.adj[31:28] == 5) begin
			t = next_pair(j,j.pc+2'd2);
			t.events = j.events | (24'd1 << j.adj[3:0]);
		end else begin
			t = next_pair(j,j.pc+1'b1);
			t.instruction = j.adj;
			t.operand = j.adj_value;
			t.urgent = j.adj[31:28] == 1;
			t.phase = DECODE;
		end
		return t;
	endfunction
	always @* begin
		next_job = local_step;
		if (just_armed && !pair_valid(local_step.adj,local_step.adj_value,cfg,local_step.pc+1'b1))
			next_job = terminal(local_step,FAILED,INVALID,0);
		else if (timing_arm) begin
			if (local_step.adj[31:28] != 1 || !cfg.authority[0]) next_job = terminal(local_step,FAILED,INVALID,0);
			else if (!voice_address(cfg,adj_addr)) next_job = terminal(local_step,FAILED,RANGE_ERR,adj_addr);
			else if (!voice_value(adj_addr[4:2],local_step.adj_value))
				next_job = terminal(local_step,FAILED,ENDPOINT,adj_addr);
			else if (local_step.operand == (timer_sample ? sample_after : edge_count) ||
			         $signed(local_step.operand-(timer_sample ? sample_after : edge_count)) < 0 || timed_late)
				next_job = terminal(local_step,FAILED,LATE,0);
			else if (reservation_busy || cooldown_conflict) next_job = terminal(local_step,FAILED,OVERLAP,0);
			else begin
				next_job.phase = TIMED;
				next_job.state = ARMED;
			end
		end else if (local_step.phase == WAIT_PHASE) begin
			if (just_armed && local_step.adj[31:28] == 5) next_job.state = ARMED;
			case (local_step.instruction[27:0])
				0,1: begin
					if (distance[31] || (just_armed && (prior_distance == 0 || prior_distance[31])))
						next_job = terminal(local_step,FAILED,LATE,0);
					else if (distance == 0) next_job = release_wait(local_step);
				end
				2: if (vblank) next_job = release_wait(local_step);
				3: if (!just_armed) next_job = release_wait(local_step);
				4: if (next_stream && next_count >= local_step.operand &&
				       (!just_armed || !stream_busy || fifo_count < local_step.operand))
					next_job = release_wait(local_step);
				default: ;
			endcase
		end else if (local_step.phase == TIMED && timed_expired)
			next_job = terminal(local_step,FAILED,LATE,0);
		else if (local_step.phase == DISK_WAIT) begin
			if (disk_failed) next_job = terminal(local_step,FAILED,ENDPOINT,32'hf0054204);
			else if (disk_done) begin
				next_job.phase = COPY_READ;
				next_job.state = RUNNING;
			end
		end else if (local_step.phase == STREAM_READ && stream) begin
			if (pcm_done) begin
				next_job = terminal(local_step,DONE,0,0);
				if (pcm_play && local_step.state < PLAYING) next_job.events = next_job.events | 24'h100000;
			end
			else begin
				if (local_step.state == BOUND) next_job.state = PRIMING;
				if (pcm_play && local_step.state < PLAYING) begin
					next_job.events = next_job.events | 24'h100000;
					next_job.state = PLAYING;
				end
				if (pcm_drain) next_job.state = DRAINING;
				if (pcm_miss) next_job.events = next_job.events | 24'h400000;
			end
		end
	end
	assign opens_timer = timing_arm && next_job.phase == TIMED;
	assign closes_timer = job.phase == TIMED && (complete_beat || stop || timed_expired);
	always_ff @(posedge clk) begin
		if (reset) job <= '0;
		else if (advance) job <= next_job;
	end
endmodule
