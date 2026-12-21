// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_list_engine #(parameter integer RAM_BITS=24) (
	input logic clk, reset, advance, frame, list_owner, complete_beat, failed_beat,
	input logic [1:0] owner, select_req, cmd,
	input logic [31:0] address, data, bus_q,
	input logic [3:0] lanes,
	input logic [17:0] sound_phase,
	input logic disk_idle, disk_done, disk_failed,
	output wire selected, error, event_irq, start_disk, disk_locked, console_locked,
	output wire [31:0] disk_target, console_target, ingress,
	output wire [3:0] timed, critical, urgent, normal,
	output wire request_write,
	output wire [31:0] request_addr, request_data,
	output logic [31:0] readback,
	output logic [2:0] refusal
);
	import cons32_list_abi::*;
	wire [11:0] offset = address[11:0];
	wire bank = offset >= 'h100 && offset < 'h300 && offset[6:0] <= 'h50;
	wire [1:0] index = offset[8:7]-2'd2;
	wire [4:0] regno = offset[6:2];
	wire global_reg = offset <= 'h18;
	assign selected = !list_owner && address[31:12] == 20'hf005e;
	assign error = cmd != 0 && (address[1:0] != 0 || lanes == 0 || cmd == 3 ||
	               !(bank || global_reg || (offset >= 'h800 && offset <= 'hd1c)));
	config_t cfg[4];
	config_t addressed;
	assign addressed = cfg[index];
	wire [3:0] active_ch, has_event, after_event, stream, disk, console, opened, closed;
	wire [3:0] tail_open, finite, at_end, bound_after, playable, sample_timer;
	wire [31:0] q[4], head[4], tail[4], capacity[4], target[4], final_word[4];
	wire [3:0] conflict;
	wire write_reg = selected && advance && cmd == 2 && !error && refusal == 0 && bank;
	wire launch = write_reg && regno == 9 && data == 4;
	assign disk_locked = |disk;
	assign console_locked = |console;
	assign start_disk = launch && addressed.authority == 4;
	assign disk_target = addressed.target;
	wire [1:0] console_index = console[0] ? 0 : console[1] ? 1 : console[2] ? 2 : 3;
	config_t console_cfg;
	assign console_cfg = cfg[console_index];
	assign console_target = console_cfg.target;
	assign event_irq = |after_event;
	always @* begin
		refusal = 0;
		if (cmd != 0 && !error && lanes != 15) refusal = 2;
		else if (cmd == 1 && !error && !(global_reg || (bank && regno != 9 && regno != 13))) refusal = 1;
		else if (cmd == 2 && !error) begin
			if (!bank) refusal = 1;
			else if (regno <= 8 || regno == 20) begin
				if (active_ch[index]) refusal = 4;
			end else case (regno)
				9: case (data)
					1,4: begin
						if (active_ch[index]) refusal = 4;
						else if (!valid_config(addressed,32'd1 << RAM_BITS,data == 4)) refusal = 3;
						else if (|conflict || (data == 4 && (addressed.authority == 4 ?
						         !disk_idle || disk_locked : console_locked))) refusal = 4;
					end
					2: refusal = 0;
					3: if (!tail_open[index] || finite[index]) refusal = 3;
					default: refusal = 3;
				endcase
				13: refusal = 0;
				18: if (!tail_open[index] || (finite[index] && data > final_word[index]) ||
				        data-tail[index] > capacity[index]-(tail[index]-head[index]))
					refusal = 3;
				default: refusal = 1;
			endcase
		end
	end
	logic [31:0] clocks, sample, video_frame;
	logic [19:0] video_phase;
	wire vblank = video_phase >= 20'd799997;
	wire [8:0] occupancy;
	wire [31:0] underruns;
	wire take, pcm_miss, pcm_done, pcm_play, pcm_drain;
	wire cancelled = (write_reg && regno == 9 && data == 2 && stream[index] ||
	                    complete_beat && failed_beat && stream[owner]);
	wire owner_change = cancelled || (|bound_after && !(|stream));
	wire push_word = complete_beat && stream[owner] && !failed_beat;
	wire [8:0] next_count = owner_change ? 0 : occupancy+{8'd0,push_word}-{8'd0,take};
	cons32_stream_fifo fifo (.clk, .reset, .advance, .owner_change, .frame(frame && |stream && !cancelled),
		.push(push_word), .data(bus_q),
		.playable(|(playable & stream)), .at_end(|(at_end & stream)), .count(occupancy),
		.misses(underruns), .ingress, .take, .start_play(pcm_play), .drain(pcm_drain), .done(pcm_done), .missed(pcm_miss));
	logic reserved, cooldown, reserved_sample;
	logic [31:0] reserved_target;
	wire window_expired = reserved_sample ? sample == reserved_target && sound_phase >= 1323 && sound_phase < 1764 :
	                      clocks+1-reserved_target == 16;
	wire too_close;
	// Only the owner of the adjacent-operand read can arm a timed write on this edge.
	cons32_list_spacing spacing (.clocks, .samples(sample), .phase(sound_phase), .previous_target(reserved_target),
		.previous_sample(reserved_sample), .target(target[owner]), .next_sample(sample_timer[owner]), .overlap(too_close));
	always_ff @(posedge clk) begin
		if (reset) begin
			clocks <= 0;
			sample <= 0;
			video_frame <= 0;
			video_phase <= 0;
			reserved <= 0;
			cooldown <= 0;
		end else if (advance) begin
			clocks <= clocks+1'b1;
			if (frame) sample <= sample+1'b1;
			if (vblank) video_frame <= video_frame+1'b1;
			video_phase <= vblank ? video_phase-20'd799997 : video_phase+2'd3;
			if (|closed) reserved <= 0;
			if (|opened) begin
				reserved <= 1;
				reserved_sample <= sample_timer[owner];
				reserved_target <= target[owner];
				cooldown <= 1;
			end else if (window_expired) cooldown <= 0;
		end
	end
	request_t requests[4], selected_request;
	assign selected_request = requests[select_req];
	assign request_write = selected_request.write_op;
	assign request_addr = selected_request.address;
	assign request_data = selected_request.data;
	genvar n;
	generate for (n=0; n<4; n=n+1) begin : channels
		config_t c;
		assign c = cfg[n];
		wire [23:0] events;
		wire w = write_reg && index == n;
		request_t r;
		assign r = requests[n];
		assign has_event[n] = |events;
		assign conflict[n] = index != n && active_ch[n] && (|(addressed.authority[23:8] & c.authority[23:8]) ||
		                     aliases_commands(addressed,c) || aliases_commands(c,addressed));
		assign normal[n] = r.valid && r.priority_level == 0;
		assign urgent[n] = r.valid && r.priority_level == 1;
		assign critical[n] = r.valid && r.priority_level == 2;
		assign timed[n] = r.valid && r.priority_level == 3;
		cons32_list_channel channel (.clk, .reset, .advance, .regno, .data, .cfg(cfg[n]), .req(requests[n]),
			.put(w && (regno <= 8 || regno == 20)), .start(w && regno == 9 && data == 1),
			.stop(w && regno == 9 && data == 2), .seal(w && regno == 9 && data == 3),
			.sys_start(launch && index == n), .publish_tail(w && regno == 18), .ack_events(w && regno == 13),
			.now_count(clocks), .sample, .frame, .vblank, .complete_beat(complete_beat && owner == n),
			.failed_beat, .bus_addr(address), .bus_q, .disk_done, .disk_failed, .sound_phase, .fifo_count(occupancy),
			.next_count, .next_stream((|bound_after) && !pcm_done), .stream_busy(|stream),
			.pcm_pop(take), .pcm_miss, .pcm_done, .pcm_play, .pcm_drain,
			.reservation_busy(reserved && !(|closed)), .cooldown_conflict(cooldown && too_close),
			.q(q[n]), .running(active_ch[n]), .events_next(after_event[n]), .event_bits(events),
			.stream(stream[n]), .disk_claim(disk[n]), .console_claim(console[n]), .opens_timer(opened[n]),
			.closes_timer(closed[n]), .timer_target(target[n]), .timer_sample(sample_timer[n]),
			.bound_after(bound_after[n]), .stream_final(at_end[n]), .stream_playable(playable[n]),
			.can_publish(tail_open[n]), .finite(finite[n]), .final_word(final_word[n]),
			.capacity(capacity[n]), .head(head[n]), .tail(tail[n]));
	end endgenerate
	always @* begin
		readback = 0;
		if (cmd == 1 && !error) begin
			if (refusal != 0) readback = {{8{lanes[3]}},{8{lanes[2]}},{8{lanes[1]}},{8{lanes[0]}}};
			else if (bank) readback = q[index];
			else case (offset[4:2])
				0: readback = 1;
				1: readback = sample;
				2: readback[3:0] = has_event;
				3: readback[8:0] = occupancy;
				4: readback = video_frame;
				5: readback = underruns;
				// Sector and console copy, and the I/O adapter of peripherals v15.
				6: readback = 19;
				default: ;
			endcase
		end
	end
endmodule
