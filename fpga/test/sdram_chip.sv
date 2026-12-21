// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns/1fs
// One AS4C32M16SB-7 on the XS-DS bus. Other-chip commands leave this chip's burst running.
module sdram_chip #(parameter integer CHIP = 0, RAM_BITS = 15, parameter bit HALF_RATE = 0, PSX96 = 0) (
	input wire clk, initialized, cs_n, ras_n, cas_n, we_n,
	input wire [12:0] a,
	input wire [1:0] ba,
	inout wire [15:0] dq
);
	// AS4C32M16SB-7, 64/96 MHz CL2 or 128 MHz CL3. All limits in chip clocks.
	localparam integer POWER = PSX96 ? 19200 : HALF_RATE ? 12800 : 25600;
	localparam integer MAX_GAP = PSX96 ? 749 : HALF_RATE ? 499 : 998;
	localparam integer ROW_CYCLE = PSX96 ? 7 : HALF_RATE ? 5 : 9;
	localparam integer ROW_DELAY = PSX96 ? 3 : HALF_RATE ? 2 : 3;
	localparam integer WRITE_GAP = PSX96 ? 5 : HALF_RATE ? 4 : 6;
	localparam integer CAS = PSX96 ? 2 : HALF_RATE ? 2 : 3;
	realtime access_ns;
	int probe_beats;
	initial begin
		access_ns = HALF_RATE || PSX96 ? 6.0 : 5.4;
		if (PSX96) begin
			if (!$value$plusargs("access_ns=%f", access_ns)) access_ns = 6.0;
			if (CHIP == 1) void'($value$plusargs("chip1_ns=%f", access_ns));
		end
	end
	localparam WORDS = 1 << (RAM_BITS-2);
	logic [15:0] memory [0:WORDS-1];
	int cycle, init_step, next_active, activated, row, bank, write_index;
	int last_refresh, refresh_count, max_refresh_gap, cold_words;
	int read_cycle[8], read_word[8];
	int write_due = -4;
	bit opened, drive, single_word, second_column, first_write;
	int first_column;
	logic [15:0] read_data;
	logic [1:0] mask_delay, read_mask;
	wire selected = cs_n == CHIP;
	wire [2:0] cmd = selected ? {ras_n,cas_n,we_n} : 3'b111;
	assign dq = drive ? read_data : 16'bz;
	initial begin
		for (int i=0; i<WORDS; i++) memory[i] = 16'ha55a;
		for (int i=0; i<8; i++) read_cycle[i] = -1;
	end

	task automatic store_beat(input int index);
		if (!initialized && (!PSX96 || probe_beats >= 2) && {a[12:11],dq} !== 0) $fatal(1, "nonzero cold-clear beat");
		if ((^a[12:11]) === 1'bx) $fatal(1, "invalid DQM");
		if (!a[11]) begin
			if ((^dq[7:0]) === 1'bx) $fatal(1, "invalid low byte");
			memory[index][7:0] = dq[7:0];
		end
		if (!a[12]) begin
			if ((^dq[15:8]) === 1'bx) $fatal(1, "invalid high byte");
			memory[index][15:8] = dq[15:8];
		end
	endtask

	task automatic column_access(input bit writing);
		int index;
		index = (row << 12) | (bank << 10) | a[9:0];
		if (!opened || ba != bank || cycle-activated < ROW_DELAY || index >= WORDS)
			$fatal(1, "chip %d invalid column cycle=%0d index=%h", CHIP, cycle, index);
		if (PSX96) begin
            // Do not allow another access until auto-precharge has completed.
            if (!writing && a[10] && next_active<cycle+5) next_active=cycle+5;
			if (writing) begin
				if (a[0]!=second_column || (!a[0] && a[10])) $fatal(1,"BL2 single-write order");
				if (second_column && index!=first_column+1) $fatal(1,"BL2 skipped upper word");
				second_column=!second_column;
				first_column=index;
			end else if (a[0] || index+1>=WORDS || read_cycle[(cycle+CAS)%8]==cycle+CAS)
				$fatal(1,"invalid BL2 read");
		end else if (single_word) begin
			if (a[10] != second_column || a[0] != second_column)
				$fatal(1, "invalid BL1 column order or auto-precharge");
			if (second_column && (index != first_column+1 || writing != first_write))
				$fatal(1, "wrong second column or direction");
			first_column = index;
			first_write = writing;
			second_column = !second_column;
		end else if ((writing && !a[10]) || a[0] || index+1 >= WORDS)
			$fatal(1, "invalid BL2 column");
		opened = !a[10];
		if (writing) begin
			if (PSX96 && probe_beats < 2) begin
				if (index != probe_beats || a[12:11] !== 0 || dq !== (a[0] ? 16'h69c3 : 16'h963c))
					$fatal(1, "bad PHY training write");
			end else if (!initialized) begin
				if (index != cold_words*2 + ((single_word || PSX96) && a[0] ? 1 : 0))
					$fatal(1, "cold clear skipped physical address");
				if ((!single_word && !PSX96) || a[0]) cold_words++;
			end
			store_beat(index);
			if (PSX96 && probe_beats < 2) probe_beats++;
			if (!single_word && !PSX96) begin
				write_index = index+1;
				write_due = cycle+1;
			end
			// Last data plus tWR and tRP, each rounded up to whole cycles.
			if (next_active < cycle+WRITE_GAP) next_active = cycle+WRITE_GAP;
		end else begin
			for (int i=0; i<(single_word ? 1 : 2); i++) begin
				read_cycle[(cycle+CAS+i)%8] = cycle+CAS+i;
				read_word[(cycle+CAS+i)%8] = index+i;
			end
		end
	endtask

	always @(posedge clk) begin
		cycle++;
		mask_delay <= a[12:11];
		read_mask <= mask_delay;
		drive <= #(access_ns) (read_cycle[cycle%8] == cycle);
		if (read_cycle[cycle%8] == cycle) begin
			if (PSX96 && cmd==3'b100) $fatal(1,"read/write collision");
			if (read_mask !== 0) $fatal(1, "masked SDRAM read");
			read_data <= #(access_ns) memory[read_word[cycle%8]];
		end
		if (cycle == write_due) store_beat(write_index);
		if (cycle <= POWER && (!PSX96 || cycle>1) && (a[12:11] !== 3 || cmd !== 3'b111)) $fatal(1, "cold start");
		if (init_step == 4 && cycle-last_refresh > MAX_GAP) $fatal(1, "chip %d refresh overdue", CHIP);
		case (cmd)
			3'b111: ;
			3'b010: begin
				if (cycle < POWER || init_step != 0 || !a[10]) $fatal(1, "power-up precharge");
				init_step = 1;
				next_active = cycle+ROW_DELAY;
			end
			3'b001: begin
				if (cycle < next_active || opened || (init_step != 1 && init_step != 2 && init_step != 4))
					$fatal(1, "refresh timing");
				if (init_step == 4) begin
					if (cycle-last_refresh > max_refresh_gap) max_refresh_gap = cycle-last_refresh;
					refresh_count++;
				end
				last_refresh = cycle;
				next_active = cycle+ROW_CYCLE;
				if (init_step < 3) init_step++;
			end
			3'b000: begin
				if (cycle < next_active || init_step != 3 || a !== (PSX96 ? 13'h221 : HALF_RATE ? 13'h020 : 13'h031) || ba != 0)
					$fatal(1, "mode set");
				single_word = a[2:0] == 0;
				init_step = 4;
				next_active = cycle+2;
			end
			3'b011: begin
				if (cycle < next_active || opened || init_step != 4) $fatal(1, "activate timing");
				opened = 1;
				activated = cycle;
				bank = ba;
				row = a;
				next_active = cycle+ROW_CYCLE; // tRC >= 63 ns and tRAS + tRP >= 42 + 21 ns
			end
			3'b101: column_access(0);
			3'b100: column_access(1);
			default: $fatal(1, "unsupported command on chip %0d", CHIP);
		endcase
	end
endmodule
