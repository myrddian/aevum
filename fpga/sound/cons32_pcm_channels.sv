// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module cons32_pcm_channels (
	input logic clk_mem, reset, guest_edge, frame, wr,
	input logic [2:0] channel,
	input logic [3:0] regno,
	input logic [31:0] data,
	output logic [31:0] readback,
	output logic valid,
	output wire [7:0] playing, wide, filtered, end_irq,
	output wire [20:0] point_addr [8],
	output wire [7:0] volume [8],
	output wire [7:0] pan [8]
);
	typedef struct packed {
		logic [20:0] base;
		logic [21:0] length, loop_start, loop_length;
	} segment_t;
	typedef struct packed {
		segment_t active, staged;
		logic dirty;
		logic [3:0] control;
		logic [21:0] position;
		logic [15:0] fraction;
		logic [19:0] rate;
		logic [7:0] volume, pan;
	} lane_t;
	typedef struct packed {
		logic [21:0] position;
		logic [15:0] fraction;
		logic ended, replace_segment, stop;
	} step_t;
	typedef struct packed {
		lane_t lane;
		step_t step;
	} row_t;
	typedef struct packed {
		logic [20:0] address;
		logic [7:0] volume, pan;
		logic playing, wide, filtered, irq;
	} output_t;

	function automatic logic fits(input segment_t s, input logic word_format);
		return !(word_format && s.base[0]) &&
		       {3'd0,s.base} + ({2'd0,s.length} << word_format) <= 24'h200000 &&
		       (s.loop_length == 0 || {1'b0,s.loop_start} + {1'b0,s.loop_length} <= {1'b0,s.length});
	endfunction

	// Consuming a frame selects the stored result immediately, even before the scan reaches this row.
	function automatic lane_t consume(input lane_t lane, input step_t step);
		lane_t result;
		result = lane;
		result.position = step.position;
		result.fraction = step.fraction;
		if (step.ended) begin
			result.dirty = 0;
			if (step.replace_segment) result.active = lane.staged;
			else result.staged = lane.active;
			if (step.stop) result.control[0] = 0;
		end
		return result;
	endfunction

	function automatic step_t predict(input lane_t lane);
		step_t step;
		logic [19:0] delta;
		logic [21:0] limit, excess, replacement_end;
		step = '0;
		step.position = lane.position;
		step.fraction = lane.fraction;
		if (lane.control[0]) begin
			delta = lane.rate + {4'b0,lane.fraction};
			step.fraction = delta[15:0];
			step.position = lane.position + {18'b0,delta[19:16]};
			limit = lane.active.loop_length == 0 ? lane.active.length :
			        lane.active.loop_start + lane.active.loop_length;
			step.ended = step.position >= limit;
			if (step.ended) begin
				excess = step.position - limit;
				step.replace_segment = lane.dirty && fits(lane.staged,lane.control[1]);
				if (step.replace_segment) begin
					replacement_end = lane.staged.loop_length == 0 ? lane.staged.length :
					                  lane.staged.loop_start + lane.staged.loop_length;
					step.stop = excess >= replacement_end;
					step.position = step.stop ? replacement_end : excess;
				end else begin
					step.stop = lane.active.loop_length == 0;
					step.position = step.stop ? lane.active.length : lane.active.loop_start + excess;
				end
				if (step.stop) step.fraction = 0;
			end
		end
		return step;
	endfunction

	logic [3:0] slots;
	logic [2:0] scan;
	logic [7:0] initialized, consumed;
	// The guest owns phase zero of each eight-clock memory slot. Service one previously
	// consumed row in the other half. Sustained guest writes cannot starve the scan.
	wire background = |slots[3:1] && consumed[scan];
	wire [2:0] index = background ? scan : channel;
	// Row writes follow their sampling slots. No client samples a simultaneous RAM read and write.
	(* ramstyle = "MLAB, no_rw_check" *) row_t rows [8];
	row_t row;
	assign row = initialized[index] ? rows[index] : '0;
	lane_t current_lane;
	assign current_lane = consumed[index] ? consume(row.lane,row.step) : row.lane;
	lane_t edited;
	always_comb begin
		case (regno)
			0: valid = data < 'h200000;
			1,2: valid = data <= 'h200000;
			3: valid = data == 0 || (data >= 8 && data <= 'h200000);
			4: valid = data <= 'h80000;
			5,6: valid = data <= 255;
			7: valid = data <= 15 && (!data[0] || fits(current_lane.staged,data[1]));
			default: valid = 0;
		endcase
	end
	wire edit = !background && wr && valid;
	always_comb begin
		edited = current_lane;
		if (edit) begin
			case (regno)
				0: edited.staged.base = data[20:0];
				1: edited.staged.length = data[21:0];
				2: edited.staged.loop_start = data[21:0];
				3: edited.staged.loop_length = data[21:0];
				4: edited.rate = data[19:0];
				5: edited.volume = data[7:0];
				6: edited.pan = data[7:0];
				7: begin
					edited.control = {data[3:1], data[0] && edited.staged.length != 0};
					edited.active = edited.staged;
					edited.dirty = 0;
					if (data[0]) begin
						edited.position = 0;
						edited.fraction = 0;
					end
				end
				default: ;
			endcase
			if (regno < 4) begin
				if (edited.control[0]) edited.dirty = 1;
				else edited.active = edited.staged;
			end
		end
	end
	step_t forecast;
	assign forecast = predict(edited);
	output_t render;
	assign render = {21'(edited.active.base + (edited.position[20:0] << edited.control[1])),
	                       edited.volume, edited.pan, edited.control[0], edited.control[1],
	                       edited.control[3], forecast.ended && edited.control[2]};
	always_comb begin
		readback = 0;
		case (regno)
			0: readback[20:0] = current_lane.staged.base;
			1: readback[21:0] = current_lane.staged.length;
			2: readback[21:0] = current_lane.staged.loop_start;
			3: readback[21:0] = current_lane.staged.loop_length;
			4: readback[19:0] = current_lane.rate;
			5: readback[7:0] = current_lane.volume;
			6: readback[7:0] = current_lane.pan;
			7: readback[3:0] = current_lane.control;
			8: readback[21:0] = current_lane.position;
			default: ;
		endcase
	end

	// Delay writeback by one memory edge so both the SDRAM snapshot and the CPU
	// sample the pre-edge bus values. Lazy reset invalidates rows without clearing the RAM.
	logic write_row, publish, clear_rows;
	logic [2:0] destination;
	row_t payload;
	output_t outputs, cached [8];
	always_ff @(posedge clk_mem) begin
		slots <= {slots[2:0],guest_edge};
		if (guest_edge && reset) scan <= 0;
		else if (slots[3]) scan <= scan + 1'b1;
		write_row <= !reset && ((guest_edge && edit) || (slots[3] && background));
		publish <= guest_edge && frame;
		clear_rows <= guest_edge && reset;
		destination <= index;
		payload <= {edited,forecast};
		outputs <= render;
		if (write_row) begin
			rows[destination] <= payload;
			cached[destination] <= outputs;
		end
		if (clear_rows) begin
			initialized <= 0;
			consumed <= 0;
		end else begin
			if (write_row) initialized[destination] <= 1;
			if (publish) consumed <= '1;
			else if (write_row) consumed[destination] <= 0;
		end
	end
	genvar i;
	generate for (i=0; i<8; i=i+1) begin : pins
		output_t view;
		assign view = edit && channel == i ? render : initialized[i] ? cached[i] : '0;
		assign playing[i] = view.playing;
		assign wide[i] = view.wide;
		assign point_addr[i] = view.address;
		assign volume[i] = view.volume;
		assign pan[i] = view.pan;
		assign filtered[i] = view.filtered;
		assign end_irq[i] = frame && view.irq;
	end endgenerate
endmodule
