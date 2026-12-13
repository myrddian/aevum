// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns/1fs
// One AS4C32M16SB-7 on the XS-DS bus. Other-chip commands leave this chip's burst running.
module sdram_chip #(parameter integer CHIP = 0, RAM_BITS = 15) (
	input wire clk, initialized, cs_n, ras_n, cas_n, we_n,
	input wire [12:0] a,
	input wire [1:0] ba,
	inout wire [15:0] dq
);
	localparam WORDS = 1 << (RAM_BITS-2);
	logic [15:0] memory [0:WORDS-1];
	int cycle, init_step, next_active, activated, row, bank, write_index;
	int last_refresh, refresh_count, max_refresh_gap, cold_words;
	int read_cycle[8], read_word[8];
	int write_due = -4;
	bit opened, drive;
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
		if (!initialized && {a[12:11],dq} !== 0) $fatal(1, "nonzero cold-clear beat");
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
		if (!opened || ba != bank || cycle-activated < 3 || (writing && !a[10]) || a[0] || index+1 >= WORDS)
			$fatal(1, "chip %d invalid column cycle=%0d index=%h", CHIP, cycle, index);
		opened = !a[10];
		if (writing) begin
			if (!initialized) begin
				if (index != cold_words*2) $fatal(1, "cold clear skipped physical address");
				cold_words++;
			end
			store_beat(index);
			write_index = index+1;
			write_due = cycle+1;
			// Last data + tWR (2 clocks) + tRP (3 clocks).
			if (next_active < cycle+6) next_active = cycle+6;
		end else begin
			for (int i=0; i<2; i++) begin
				read_cycle[(cycle+3+i)%8] = cycle+3+i;
				read_word[(cycle+3+i)%8] = index+i;
			end
		end
	endtask

	always @(posedge clk) begin
		cycle++;
		mask_delay <= a[12:11];
		read_mask <= mask_delay;
		drive <= #5.4 (read_cycle[cycle%8] == cycle);
		if (read_cycle[cycle%8] == cycle) begin
			if (read_mask !== 0) $fatal(1, "masked SDRAM read");
			read_data <= #5.4 memory[read_word[cycle%8]];
		end
		if (cycle == write_due) store_beat(write_index);
		if (cycle <= 25600 && (a[12:11] !== 3 || cmd !== 3'b111)) $fatal(1, "cold start");
		if (init_step == 4 && cycle-last_refresh > 998) $fatal(1, "chip %d refresh overdue", CHIP);
		case (cmd)
			3'b111: ;
			3'b010: begin
				if (cycle < 25600 || init_step != 0 || !a[10]) $fatal(1, "power-up precharge");
				init_step = 1;
				next_active = cycle+3;
			end
			3'b001: begin
				if (cycle < next_active || opened || (init_step != 1 && init_step != 2 && init_step != 4))
					$fatal(1, "refresh timing");
				if (init_step == 4) begin
					if (cycle-last_refresh > max_refresh_gap) max_refresh_gap = cycle-last_refresh;
					refresh_count++;
				end
				last_refresh = cycle;
				next_active = cycle+9;
				if (init_step < 3) init_step++;
			end
			3'b000: begin
				if (cycle < next_active || init_step != 3 || a !== 13'h031 || ba != 0) $fatal(1, "mode set");
				init_step = 4;
				next_active = cycle+2;
			end
			3'b011: begin
				if (cycle < next_active || opened || init_step != 4) $fatal(1, "activate timing");
				opened = 1;
				activated = cycle;
				bank = ba;
				row = a;
				next_active = cycle+9; // tRC >= 63 ns and tRAS + tRP >= 42 + 21 ns
			end
			3'b101: column_access(0);
			3'b100: column_access(1);
			default: $fatal(1, "unsupported command on chip %0d", CHIP);
		endcase
	end
endmodule
