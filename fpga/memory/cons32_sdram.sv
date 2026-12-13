// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// MiSTer XS-DS 128 MiB, 128 MHz memory clock. Byte addresses interleave chips every 2 KiB.
module cons32_sdram #(parameter integer RAM_BITS = 24, SOUND_BITS = 0, ROM_BITS = 0,
                       parameter bit BUS_AGE = 0) (
	input logic clk_mem, power_reset, cpu_reset, host_hold, rom_upload,
	input logic external_age,
	input logic [1:0] age, command,
	input logic [31:0] address, wdata,
	input logic [3:0] lanes,
	input logic aux_valid, aux_write, aux_urgent,
	input logic [18:0] aux_word,
	input logic [31:0] aux_data,
	output wire aux_accept, aux_reply, aux_other, guest_edge,
	output wire [31:0] aux_q,
	output logic cpu_clk, initialized, ready, error,
	output logic [31:0] rdata,
	output wire SDRAM_CLK, SDRAM_nRAS, SDRAM_nCAS, SDRAM_nWE,
	output logic SDRAM_nCS,
	output logic [12:0] SDRAM_A,
	output logic [1:0] SDRAM_BA,
	inout wire [15:0] SDRAM_DQ
);
	localparam [2:0] POWER_WAIT=0, CLOSE_ALL=1, REFRESH_1=2, REFRESH_2=3, MODE_SET=4, CLEAR=5, DRAIN=6, RUN=7;
	localparam [2:0] NOP=3'b111, ACTIVE=3'b011, READ=3'b101, WRITE=3'b100;
	localparam [2:0] PRECHARGE=3'b010, REFRESH=3'b001, MODE=3'b000;
	logic [2:0] state, phase;
	logic [11:0] power_slots;
	logic init_chip, refresh_chip;
	logic [5:0] refresh_age;
	localparam ROM_START = (1 << RAM_BITS) + (SOUND_BITS == 0 ? 0 : 1 << SOUND_BITS);
	localparam LAST_CLEAR = (ROM_START + (ROM_BITS == 0 ? 0 : 1 << ROM_BITS))/4 - 1;
	wire [26:0] target_byte = ROM_BITS != 0 && address[31:17] == 15'h7fff ?
	                          27'(ROM_START) + {10'd0,address[16:0]} : address[26:0];
	logic [$clog2(LAST_CLEAR+1)-1:0] clear_word;
	logic auxiliary, paired, crosses_chip;
	logic [12:0] following_row;
	logic [1:0] following_bank;
	wire [18:0] following_word = aux_word + 19'd1;
	wire [26:0] following_byte = (27'd1 << RAM_BITS) + {6'd0,following_word,2'd0};
	logic [31:0] aux_payload;
	logic [15:0] aux_low;
	assign guest_edge = phase == 0;
	logic [3:0] remaining;
	logic burst, writing, clearing, chip;
	logic [1:0] bank;
	logic [9:0] column;
	logic [31:0] read_word, accepted_data;
	logic [3:0] accepted_lanes;
	wire start_read, finish_write;
	assign initialized = state == RUN;
	assign SDRAM_CLK = clk_mem;

	wire take_high = !auxiliary && burst && !writing && remaining == 1;
	wire [31:0] memory_data = {take_high ? SDRAM_DQ : read_word[31:16], read_word[15:0]};

	cons32_ram_bus #(.RAM_BITS(RAM_BITS), .ROM_BITS(ROM_BITS), .BUS_AGE(BUS_AGE)) endpoint (
		.cpu_clk, .rom_upload, .external_age, .age, .reset(cpu_reset), .hold(host_hold), .initialized,
		.command, .address, .lanes,
		.memory_data, .ready, .error, .rdata, .start_read, .finish_write
	);

	// Phase zero clocks the guest. Its synchronous request is on the bus during the preceding half-cycle.
	always_ff @(posedge clk_mem) begin
		if (power_reset) begin
			phase <= 1;
			cpu_clk <= 0;
		end else begin
			phase <= phase + 1'b1;
			if (phase == 0) cpu_clk <= 1;
			if (phase == 4) cpu_clk <= 0;
		end
	end

	wire free_slot = remaining == 0;
	wire window = phase >= 5 || phase == 0;
	wire guest_access = initialized && ((window && (start_read || finish_write)) ||
	                    (SOUND_BITS != 0 && start_read && phase >= 1 && phase <= 4));
	// At phases 5/6 a refresh can recover before the following transfer's deadline.
	wire refresh_window = state == CLEAR || (initialized && (phase == 5 || phase == 6));
	wire urgent = SOUND_BITS != 0 && initialized && aux_valid && aux_urgent;
	wire refresh = free_slot && refresh_window && refresh_age >= 54 && !guest_access && !urgent;
	// Paired bursts need eleven clocks. Later slots can fit a nine-clock single burst.
	// During the first write edge, a phase-six single leaves phase seven for its main-RAM ACT.
	wire early_slot = phase >= 1 && phase <= 5;
	wire late_slot = phase == 6 && command == 2;
	wire pair_read = !aux_write && phase >= 1 && phase <= 4;
	assign aux_accept = SOUND_BITS != 0 && initialized && free_slot && aux_valid &&
	                    !start_read && !finish_write && (urgent || ((early_slot || late_slot) && refresh_age < 54));
	wire activate = free_slot && (guest_access || aux_accept || (state == CLEAR && !refresh));
	wire [26:0] byte_addr = state == CLEAR ? 27'(clear_word) << 2 :
	                       aux_accept ? (27'd1 << RAM_BITS) + {6'd0,aux_word,2'b0} : target_byte;

	always_ff @(posedge clk_mem) begin
		if (power_reset) begin
			state <= POWER_WAIT;
			power_slots <= 0;
			init_chip <= 0;
			clear_word <= 0;
		end else if (state == POWER_WAIT && phase == 0) begin
			if (power_slots == 3199) state <= CLOSE_ALL;
			else power_slots <= power_slots + 1'b1;
		end else if (state >= CLOSE_ALL && state <= MODE_SET && phase == 0) begin
			init_chip <= !init_chip;
			if (init_chip) state <= state + 1'b1;
		end else if (state == CLEAR && activate) begin
			clear_word <= clear_word + 1'b1;
			if (clear_word == $bits(clear_word)'(LAST_CLEAR)) state <= DRAIN;
		end else if (state == DRAIN && free_slot && phase == 1) state <= RUN;
	end

	always_ff @(posedge clk_mem) begin
		if (power_reset) begin
			refresh_age <= 0;
			refresh_chip <= 0;
		end else if (refresh) begin
			refresh_chip <= !refresh_chip;
			refresh_age <= 0;
		end else if (state >= CLEAR && phase == 0 && !(&refresh_age))
			refresh_age <= refresh_age + 1'b1;
	end

	always_ff @(posedge clk_mem) begin
		if (power_reset) begin
			remaining <= 0;
			burst <= 0;
			auxiliary <= 0;
			paired <= 0;
		end else if (activate || refresh) begin
			auxiliary <= aux_accept;
			paired <= aux_accept && pair_read;
			if (aux_accept) begin
				aux_payload <= aux_data;
				crosses_chip <= &aux_word[8:0];
				following_row <= following_byte[26:14];
				following_bank <= following_byte[13:12];
			end
			remaining <= aux_accept && pair_read ? 4'd10 : 4'd8; // next ACT or REF at least 9 clocks later (70.3125 ns)
			burst <= activate;
			writing <= state == CLEAR || finish_write || (aux_accept && aux_write);
			clearing <= state == CLEAR;
			chip <= byte_addr[11];
			bank <= byte_addr[13:12];
			column <= byte_addr[10:1];
		end else if (!free_slot) remaining <= remaining - 1'b1;
	end

	// Latch byte enables only on the write's READY edge. A canceled write masks both beats.
	always_ff @(posedge clk_mem) begin
		if (phase == 0) begin
			accepted_lanes <= finish_write ? lanes : 4'b0;
			accepted_data <= wdata;
		end
		if (!auxiliary && burst && !writing && remaining == 2) read_word[15:0] <= SDRAM_DQ;
		if (!auxiliary && burst && !writing && remaining == 1) read_word[31:16] <= SDRAM_DQ;
	end

	// Consecutive words use the open row, or the other die across a 2 KiB stripe.
	// At a stripe boundary, activate the second die one fast clock after the first.
	wire open_following = paired && crosses_chip && remaining == 10;
	wire second_read = burst && paired && remaining == 6;
	wire first_beat = burst && remaining == (paired ? 8 : 6);
	always_ff @(posedge clk_mem)
		if (auxiliary && !writing && ((paired && remaining == 4) || remaining == 2)) aux_low <= SDRAM_DQ;
	assign aux_reply = auxiliary && !writing && ((paired && remaining == 3) || remaining == 1);
	assign aux_other = paired && remaining == 1;
	assign aux_q = {SDRAM_DQ, aux_low};
	wire second_beat = burst && remaining == 5;
	wire live_write = first_beat && phase == 0;
	wire [3:0] enables = clearing || auxiliary ? 4'hf : live_write ? (finish_write ? lanes : 4'h0) : accepted_lanes;
	wire [31:0] payload = clearing ? 32'b0 : auxiliary ? aux_payload : live_write ? wdata : accepted_data;
	wire drive = !power_reset && writing && (first_beat || second_beat);
	assign SDRAM_DQ = drive ? (first_beat ? payload[15:0] : payload[31:16]) : 16'bz;

	logic [2:0] pins;
	assign {SDRAM_nRAS,SDRAM_nCAS,SDRAM_nWE} = pins;
	always_comb begin
		pins = NOP;
		SDRAM_nCS = chip;
		SDRAM_BA = bank;
		SDRAM_A = 0;
		if (power_reset || state == POWER_WAIT) begin
			SDRAM_nCS = 0;
			SDRAM_A[12:11] = 3;
		end else if (state < CLEAR) begin
			SDRAM_nCS = init_chip;
			SDRAM_BA = 0;
			if (phase == 2) begin
				case (state)
					CLOSE_ALL: begin
						pins = PRECHARGE;
						SDRAM_A[10] = 1;
					end
					MODE_SET: begin
						pins = MODE;
						SDRAM_A = 13'h031;
					end
					default: pins = REFRESH;
				endcase
			end
		end else if (refresh) begin
			pins = REFRESH;
			SDRAM_nCS = refresh_chip;
		end else if (activate) begin
			pins = ACTIVE;
			SDRAM_nCS = byte_addr[11];
			SDRAM_BA = byte_addr[13:12];
			SDRAM_A = byte_addr[26:14];
		end else if (open_following) begin
			pins = ACTIVE;
			SDRAM_nCS = !chip;
			SDRAM_BA = following_bank;
			SDRAM_A = following_row;
		end else if (first_beat || second_read) begin
			pins = writing ? WRITE : READ;
			SDRAM_A[10] = !paired || crosses_chip || second_read;
			SDRAM_A[9:0] = second_read ? column + 10'd2 : column;
			if (second_read && crosses_chip) begin
				SDRAM_nCS = !chip;
				SDRAM_BA = following_bank;
			end
			if (writing) SDRAM_A[12:11] = ~enables[1:0];
		end else if (writing && second_beat) SDRAM_A[12:11] = ~enables[3:2];
	end
endmodule
