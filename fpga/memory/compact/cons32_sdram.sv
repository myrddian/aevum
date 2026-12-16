// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// MiSTer XS-DS 128 MiB, 128 MHz controller, 64 MHz pins. Byte addresses interleave chips every 2 KiB.
module cons32_sdram #(parameter integer RAM_BITS = 24, SOUND_BITS = 0, ROM_BITS = 0,
                       parameter bit BUS_AGE = 0, CACHE = 1, REGISTERED_STORE = 0,
                       parameter integer PREFETCH_WORDS = 0) (
	input logic clk_mem, power_reset, cpu_reset, host_hold, rom_upload,
	input logic external_age,
	input logic [1:0] age, command,
	input logic [31:0] address, wdata,
	input logic [3:0] lanes,
	input logic aux_valid, aux_write,
	input logic [15:0] aux_word,
	input logic [31:0] aux_data,
	output wire aux_accept, aux_reply,
	output wire [31:0] aux_q,
	input wire cpu_clk,
	output logic initialized, ready, error,
	output logic [31:0] rdata,
	output wire SDRAM_CLK, SDRAM_nRAS, SDRAM_nCAS, SDRAM_nWE,
	output logic SDRAM_nCS,
	output logic [12:0] SDRAM_A,
	output logic [1:0] SDRAM_BA,
	inout wire [15:0] SDRAM_DQ
);
	localparam [2:0] NOP=3'b111, ACTIVE=3'b011, READ=3'b101, WRITE=3'b100;
	localparam [2:0] PRECHARGE=3'b010, REFRESH=3'b001, MODE=3'b000;
	localparam ROM_START = (1 << RAM_BITS) + (1 << SOUND_BITS);
	localparam LAST_CLEAR = (ROM_START + (1 << ROM_BITS))/4 - 1;
	typedef enum logic [2:0] {POWER_WAIT, CLOSE_ALL, REFRESH_1, REFRESH_2,
	                          MODE_SET, CLEAR, DRAIN, RUN} init_t;
	init_t state;
	logic [2:0] phase;
	wire guest_edge = phase == 0;
	wire running = state == RUN;
	wire launch = phase[0];
	(* preserve *) logic pin_clock;
	always_ff @(posedge clk_mem) pin_clock <= !power_reset && !launch;
	assign SDRAM_CLK = pin_clock;

	always_ff @(posedge cpu_clk or posedge power_reset) begin
		if (power_reset) initialized <= 0;
		else initialized <= running;
	end

	always_ff @(posedge clk_mem) begin
		// The PLL supplies both clocks. Cold reset falls after phase zero.
		if (power_reset) phase <= 1;
		else phase <= phase + 1'b1;
	end

	// One ordered slot. A write is irrevocable on the accepting CPU edge.
	// A canceled read drains before a new request can overwrite its address.
	logic sent, accepted, ack, read_pending, slot_store;
	logic [31:0] slot_address, slot_data, reply, response;
	logic [3:0] slot_lanes;
	wire valid_read, valid_write, eligible;
	wire [31:0] masked, read_data;
	wire busy = sent != ack;
	wire match_read = read_pending && command == 1 && address == slot_address;
	cons32_ram_bus #(.RAM_BITS(RAM_BITS), .ROM_BITS(ROM_BITS),
		.BUS_AGE(BUS_AGE), .REGISTERED_STORE(REGISTERED_STORE)) endpoint (
		.cpu_clk, .rom_upload, .external_age, .age, .reset(cpu_reset), .hold(host_hold), .initialized,
		.command, .address, .lanes, .memory_data(read_data), .ready(eligible), .error, .rdata(masked),
		.start_read(valid_read), .finish_write(valid_write)
	);
	wire issue_read = valid_read || (eligible && !error && command == 1);
	wire main_ram = address[31:RAM_BITS] == 0;
	wire [10:0] index = address[12:2];
	logic [43:0] words[0:2047];
	logic [43:0] lookup;
	logic [10:0] sweep = 0;
	logic cached;
	logic [31:0] cached_data;
	wire hit = CACHE && main_ram && lookup[43:32] == {1'b1,address[23:13]};
	wire from_cache = CACHE && cached && command == 1 && main_ram;
	assign read_data = from_cache ? cached_data : response;
	assign ready = error || (eligible && from_cache) || (!busy && (valid_write || (eligible && match_read)));
	assign rdata = ready ? masked : 0;

	// One 32-bit word per line. Every guest writer uses this same port.
	// The power-up delay alone provides 3200 sweep clocks before cold clear.
	always_ff @(negedge cpu_clk) lookup <= words[index];
	always_ff @(posedge cpu_clk) begin
		if (!initialized) begin
			words[sweep] <= 0;
			sweep <= sweep + 1'b1;
		end else if (ready && !error && main_ram) begin
			if (valid_write) words[index] <= {&lanes,address[23:13],wdata};
			else if (!from_cache) words[index] <= {1'b1,address[23:13],response};
		end
	end
	always_ff @(posedge cpu_clk) begin
		if (!initialized || cpu_reset) cached <= 0;
		else if (!host_hold) begin
			cached <= issue_read && !ready && hit;
			cached_data <= lookup[31:0];
		end
	end

	// Both beats have already been sampled. Hand the stable word and
	// its acknowledgement to the CPU together before its next rising edge.
	always_ff @(negedge cpu_clk) begin
		if (!initialized) ack <= 0;
		else begin
			ack <= accepted;
			if (ack != accepted) response <= reply;
		end
	end

	always_ff @(posedge cpu_clk) begin
		if (!initialized) begin
			sent <= 0;
			read_pending <= 0;
		end else begin
			if (cpu_reset) read_pending <= 0;
			else if (!host_hold) begin
				if (!match_read || ready) read_pending <= 0;
				if (!busy && (valid_write || (issue_read && !match_read && !hit))) begin
					sent <= !sent;
					slot_address <= address;
					slot_data <= wdata;
					slot_lanes <= lanes;
					slot_store <= valid_write;
					read_pending <= !valid_write;
				end
			end
		end
	end

	// CS always precedes the first command by a NOP. The two chips have
	// opposite CS polarity and share A[12:11] as their byte masks.
	logic [11:0] power_slots;
	logic init_chip, refresh_chip;
	logic [8:0] refresh_age;
	logic [$clog2(LAST_CLEAR+1)-1:0] clear_word;
	logic [3:0] step;
	logic auxiliary, writing;
	logic [26:0] location;
	(* preserve *) logic [15:0] dq_in, low_half;
	logic [31:0] payload;
	logic [3:0] enables;
	wire idle = launch && step == 0;
	wire service = state == CLEAR || running;
	wire refresh = idle && service && refresh_age >= 440;
	wire guest = sent != accepted;
	wire pending = running && idle && !refresh;
	assign aux_accept = pending && aux_valid && !guest;
	// One ordered stream, separate from the CSC cache. The controller
	// can consume the head and launch a refill on the same M edge.
	localparam integer DEPTH = PREFETCH_WORDS > 0 ? PREFETCH_WORDS : 1;
	localparam integer COUNT_BITS = $clog2(DEPTH+1);
	logic [31:0] stream_head, stream_tail;
	logic [31:0] fifo[0:DEPTH-1];
	logic [COUNT_BITS-1:0] level;
	logic streaming, ahead_read;
	wire forward = pending && guest && !slot_store && level != 0 && slot_address == stream_head;
	wire ahead_issue = pending && streaming && !aux_valid && (!guest || forward) &&
		(level < COUNT_BITS'(DEPTH) || forward);
	wire issue = idle && !refresh && (state == CLEAR ||
		(running && ((guest && !forward) || aux_accept || ahead_issue)));
	wire [26:0] guest_byte = slot_address[31:17] == 15'h7fff ?
	                         27'(ROM_START) + {10'd0,slot_address[16:0]} : slot_address[26:0];
	wire [26:0] target = state == CLEAR ? 27'(clear_word) << 2 :
	                     aux_accept ? (27'd1 << RAM_BITS) + {9'd0,aux_word,2'b0} :
	                     ahead_issue ? stream_tail[26:0] : guest_byte;
	wire power_done = guest_edge && power_slots == 3199;
	wire init_select = state >= CLOSE_ALL && state <= MODE_SET && phase == 1;
	wire init_command = state >= CLOSE_ALL && state <= MODE_SET && phase == 3;

	always_ff @(posedge clk_mem) begin
		if (power_reset) begin
			state <= POWER_WAIT;
			power_slots <= 0;
			init_chip <= 0;
			clear_word <= 0;
		end else if (state == POWER_WAIT && guest_edge) begin
			if (power_done) state <= CLOSE_ALL;
			else power_slots <= power_slots + 1'b1;
		end else if (state >= CLOSE_ALL && state <= MODE_SET && guest_edge) begin
			init_chip <= !init_chip;
			if (init_chip) state <= init_t'(state + 1'b1);
		end else if (state == CLEAR && issue) begin
			clear_word <= clear_word + 1'b1;
			if (clear_word == $bits(clear_word)'(LAST_CLEAR)) state <= DRAIN;
		end else if (state == DRAIN && idle && phase == 1) state <= RUN;
	end

	// Fill only a contiguous run within one 2 KiB stripe. A different
	// read or any write to that stripe invalidates the complete run.
	wire [31:0] next_word = slot_address + 32'd4;
	always_ff @(posedge clk_mem) begin
		if (power_reset || !running || PREFETCH_WORDS == 0) begin
			level <= 0;
			ahead_read <= 0;
			streaming <= 0;
			stream_head <= '1;
			stream_tail <= 0;
		end else begin
			if (issue) ahead_read <= ahead_issue;
			if (pending && guest && slot_store) begin
				if (slot_address[31:11] == stream_head[31:11]) begin
					level <= 0;
					streaming <= 0;
					stream_head <= '1;
				end
			end else if (forward) begin
				stream_head <= next_word;
				level <= level - 1'b1;
				for (int i=1; i<DEPTH; i++) fifo[i-1] <= fifo[i];
			end else if (pending && guest) begin
				level <= 0;
				streaming <= slot_address == stream_head && slot_address[31:RAM_BITS] == 0 &&
					!(&slot_address[10:2]);
				stream_head <= slot_address[31:RAM_BITS] == 0 ? next_word : '1;
				stream_tail <= next_word;
			end else if (launch && step == 9 && ahead_read) begin
				for (int i=0; i<DEPTH; i++)
					if (level == COUNT_BITS'(i)) fifo[i] <= {dq_in,low_half};
				level <= level + 1'b1;
				stream_tail <= stream_tail + 32'd4;
				if (&stream_tail[10:2]) streaming <= 0;
			end
		end
	end

	// The per-chip refresh interval includes at most two outstanding bursts.
	// Alternate chips within 460 fast clocks, below 7.8 us per chip.
	logic refreshing;
	always_ff @(posedge clk_mem) begin
		if (power_reset) begin
			refresh_age <= 0;
			refresh_chip <= 0;
			step <= 0;
			refreshing <= 0;
			accepted <= 0;
		end else begin
			if (refresh) begin
				refresh_age <= 0;
				refresh_chip <= !refresh_chip;
			end else if (state >= CLEAR) refresh_age <= refresh_age + 1'b1;
			if (refresh || issue) begin
				step <= 1;
				refreshing <= refresh;
			end else if (launch && !idle) begin
				if (refreshing && step == 4) step <= 0;
				else if (!refreshing && writing && step == 7) step <= 0;
				else if (step == 9) step <= 0;
				else case (step)
					1: step <= 2;
					2: step <= 3;
					3: step <= 4;
					4: step <= 5;
					5: step <= 6;
					6: step <= 7;
					7: step <= 8;
					8: step <= 9;
					default: step <= 0;
				endcase
			end
			if (issue) begin
				location <= target;
				auxiliary <= aux_accept;
				writing <= state == CLEAR || (!ahead_issue && (aux_accept ? aux_write : slot_store));
				payload <= state == CLEAR ? 0 : aux_accept ? aux_data : slot_data;
				enables <= state == CLEAR || aux_accept ? 4'hf : slot_lanes;
				if (running && !aux_accept && !ahead_issue && slot_store) accepted <= sent;
			end
			if (forward || (launch && step == 9 && !auxiliary && !ahead_read)) accepted <= sent;
		end
	end

	// Two BL1 reads. Each READ is sampled by the chip one half-cycle
	// after issue. CL2 data reaches the pad register at steps 7 and 9.
	logic reply_valid;
	always_ff @(posedge clk_mem) begin
		if (!launch) dq_in <= SDRAM_DQ;
		if (launch && step == 7 && !writing) low_half <= dq_in;
		if (forward) reply <= fifo[0];
		else if (launch && step == 9 && !ahead_read) reply <= {dq_in,low_half};
		reply_valid <= !power_reset && launch && step == 9 && auxiliary;
	end
	assign aux_reply = reply_valid;
	assign aux_q = reply;

	// A[12:11] double as DQM. Prepare them on the intervening 128 MHz
	// edge, after step and location settle. Only the pad registers launch
	// on the next odd phase. POWER_WAIT ends on that preparation edge.
	(* preserve *) logic [1:0] upper_next;
	always_ff @(posedge clk_mem) begin
		if (power_reset) upper_next <= 2'b11;
		else if (!launch) begin
			if (state == POWER_WAIT && !power_done) upper_next <= 2'b11;
			else if (step == 1) upper_next <= location[26:25];
			else if (!refreshing && writing && step == 3) upper_next <= ~enables[1:0];
			else if (!refreshing && writing && step == 5) upper_next <= ~enables[3:2];
			else upper_next <= 0;
		end
	end

	// All external outputs, including the tri-state enable, launch together.
	logic [2:0] pins;
	logic [15:0] dq_out;
	logic drive;
	// Decide one SDRAM cycle before each BL1 write. The pad enable
	// depends only on this registered decision and the reset override.
	logic drive_next;
	always_ff @(posedge clk_mem) begin
		if (power_reset) drive_next <= 0;
		else if (launch) drive_next <= writing && !refreshing && (step == 2 || step == 4);
	end
	assign {SDRAM_nRAS,SDRAM_nCAS,SDRAM_nWE} = pins;
	assign SDRAM_DQ = drive ? dq_out : 16'bz;
	always_ff @(posedge clk_mem) begin
		if (launch || power_reset) begin
			pins <= NOP;
			SDRAM_A[12:11] <= power_reset ? 2'b11 : upper_next;
			SDRAM_A[10:0] <= 0;
			SDRAM_BA <= 0;
			drive <= !power_reset && drive_next;
			dq_out <= step == 3 ? payload[15:0] : payload[31:16];
			if (power_reset || state == POWER_WAIT) begin
				SDRAM_nCS <= 0;
			end else if (init_select) SDRAM_nCS <= init_chip;
			else if (init_command) begin
				case (state)
					CLOSE_ALL: begin
						pins <= PRECHARGE;
						SDRAM_A[10] <= 1;
					end
					MODE_SET: begin
						pins <= MODE;
						SDRAM_A[10:0] <= 11'h020;
					end
					default: pins <= REFRESH;
				endcase
			end else if (refresh) SDRAM_nCS <= refresh_chip;
			else if (issue) SDRAM_nCS <= target[11];
			else if (step == 1) begin
				pins <= refreshing ? REFRESH : ACTIVE;
				SDRAM_A[10:0] <= location[24:14];
				SDRAM_BA <= location[13:12];
			end else if (!refreshing && (step == 3 || step == 5)) begin
				// A10 requests auto-precharge only on the second column.
				// A0 selects the halfword inside the aligned guest word.
				pins <= writing ? WRITE : READ;
				SDRAM_BA <= location[13:12];
				SDRAM_A[10:0] <= {step == 5,location[10:2],step == 5};
			end
		end
	end
endmodule
