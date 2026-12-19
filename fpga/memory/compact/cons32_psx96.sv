//
// sdram
// Copyright (c) 2015-2019 Sorgelig
//
// Some parts of SDRAM code used from project:
// http://hamsterworks.co.nz/mediawiki/index.php/Simple_SDRAM_Controller
//
// This source file is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published
// by the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This source file is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.
// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted 2026-12-17 for CONS-32 from MiSTer-devel/PSX_MiSTer
// 94c0dec69e6c062b0790851d1ea0e68974f80726 rtl/sdram.sv
// Replace PSX channel/clock glue with an ordered physical port. Preserve the
// BL2 read sequencer and RW1/RW2 write loop, bounded to one aligned line.
// Both external chips share address and byte masks (A12,A11). Select a
// chip one NOP ahead of each command sequence, including refresh.
module cons32_psx96 (
    input wire clk, clk_pin, init,
    input wire valid, writing, line,
    input wire [26:0] address,
    input wire [127:0] data,
    input wire [3:0] lanes,
    output wire accept, idle,
    output reg read_valid,
    output reg [127:0] result,
    output wire SDRAM_CLK, SDRAM_nRAS, SDRAM_nCAS, SDRAM_nWE, SDRAM_nCS,
    output reg [12:0] SDRAM_A,
    output reg [1:0] SDRAM_BA,
    inout wire [15:0] SDRAM_DQ
);
assign SDRAM_nCS  = chip;
assign SDRAM_nRAS = command[2];
assign SDRAM_nCAS = command[1];
assign SDRAM_nWE  = command[0];
localparam BURST_LENGTH        = 8;
// 000=1, 001=2, 010=4, 011=8
//(BURST_LENGTH == 8) ? 3'b011 : (BURST_LENGTH == 4) ? 3'b010 : (BURST_LENGTH == 2) ? 3'b001 : 3'b000;
// we do 4 bursts of 2 words(16bit) for every line read.
// The reason is that a burst of 8 will wrap inside the page.
// e.g. reading address 6,7,8,.. is not possible, it will read 6,7,0,.. instead
// as bursts of 2 can be done back-to-back,
// this does not have any latency or bandwidth penalty compared to full 8 word burst
localparam BURST_CODE          = 3'b001;
localparam ACCESS_TYPE         = 1'b0;     // 0=sequential, 1=interleaved
localparam CAS_LATENCY         = 3'd2;     // 2 for < 100MHz, 3 for >100MHz
localparam OP_MODE             = 2'b00;    // only 00 (standard operation) allowed
localparam NO_WRITE_BURST      = 1'b1;     // 0= write burst enabled, 1=only single access write
localparam MODE                = {3'b000, NO_WRITE_BURST, OP_MODE, CAS_LATENCY, ACCESS_TYPE, BURST_CODE};
// 96 MHz, 200 us plus setup. Reserve 50 ticks for a full operation,
// staggered chip selection and rounding before the 750-tick deadline.
localparam sdram_startup_cycles = 15'd19300;
localparam cycles_per_refresh = 15'd700;
localparam startup_refresh_max = 15'h7fff;
// SDRAM commands
wire [2:0] CMD_NOP             = 3'b111;
wire [2:0] CMD_ACTIVE          = 3'b011;
wire [2:0] CMD_READ            = 3'b101;
wire [2:0] CMD_WRITE           = 3'b100;
wire [2:0] CMD_PRECHARGE       = 3'b010;
wire [2:0] CMD_AUTO_REFRESH    = 3'b001;
wire [2:0] CMD_LOAD_MODE       = 3'b000;

reg [14:0] refresh_count = startup_refresh_max - sdram_startup_cycles;
reg  [2:0] command = 3'b111;
reg        chip;

localparam STATE_STARTUP = 0;
localparam STATE_WAIT    = 1;
localparam STATE_RW1     = 2;
localparam STATE_RW2     = 3;
localparam STATE_IDLE    = 4;
localparam STATE_IDLE_1  = 5;
localparam STATE_IDLE_2  = 6;
localparam STATE_IDLE_3  = 7;
localparam STATE_IDLE_4  = 8;
localparam STATE_IDLE_5  = 9;
localparam STATE_IDLE_6  = 10;
localparam STATE_IDLE_7  = 11;
localparam STATE_IDLE_8  = 12;
localparam STATE_IDLE_9  = 13;
localparam STATE_RFSH    = 14;
localparam STATE_ACT = 15, STATE_RFSH1 = 16, STATE_RFSH2 = 17, STATE_RCD = 18;
reg [4:0] state = STATE_STARTUP;
reg [26:0] saved_addr;
reg [12:0] cas_addr;
reg [127:0] saved_data;
reg [3:0] saved_be;
reg saved_wr, saved_128read;
reg [1:0] remaining;
reg [15:0] dq_out;
reg drive;
assign SDRAM_DQ = drive ? dq_out : 16'bz;
// Keep the I/O capture free running. For READ at tick 0, the CL2 first
// halfword reaches the input register at tick 3 or 4. Select the beat
// in the assembly sequencer, without gating or muxing the DQ pins.
reg [15:0] dq_reg;
always @(posedge clk) dq_reg <= SDRAM_DQ;
localparam FIRST_BEAT = CAS_LATENCY + BURST_LENGTH + 1;
reg [FIRST_BEAT:0] data_ready_delay1;
reg line_read;
wire refresh_due = refresh_count >= cycles_per_refresh;
// Before the port's mandatory cold clear, write a complementary pair
// to column zero on each chip. At the normal first beat we see either
// the low marker or (one tick early) the high marker. Never acknowledge
// these private transfers on the port. Warm CPU reset leaves RAM alone.
localparam [31:0] PROBE = 32'h69c3_963c;
reg [1:0] early;
reg calibrated = 0, probe_chip = 0, probe_read = 0;
assign idle = !init && calibrated && state == STATE_IDLE && !refresh_due;
assign accept = idle && valid;

always @(posedge clk) begin
    data_ready_delay1 <= data_ready_delay1 >> 1;
   if(data_ready_delay1[7]) result[ 15: 00]  <= dq_reg;
   if(data_ready_delay1[6]) result[ 31: 16]  <= dq_reg;
   if(data_ready_delay1[5]) result[ 47: 32]  <= dq_reg;
   if(data_ready_delay1[4]) result[ 63: 48]  <= dq_reg;
   if(data_ready_delay1[3]) result[ 79: 64]  <= dq_reg;
   if(data_ready_delay1[2]) result[ 95: 80]  <= dq_reg;
   if(data_ready_delay1[1]) result[111: 96]  <= dq_reg;
   if(data_ready_delay1[0]) result[127:112]  <= dq_reg;
    read_valid <= calibrated && (line_read ? data_ready_delay1[0] : data_ready_delay1[6]);
    if (!calibrated && data_ready_delay1[6]) begin
        early[probe_chip] <= result[15:0] == PROBE[31:16];
        calibrated <= probe_chip;
        probe_chip <= 1;
        probe_read <= 0;
    end
    refresh_count <= refresh_count + 1'd1;
    drive <= 0;
    command <= CMD_NOP;
    case (state)
         STATE_STARTUP: begin
            SDRAM_A    <= 13'h1800;
            SDRAM_BA   <= 0;

            if (refresh_count == (startup_refresh_max-64)) chip <= 0;
            if (refresh_count == (startup_refresh_max-32)) chip <= 1;

            // All the commands during the startup are NOPS, except these
            if (refresh_count == startup_refresh_max-63 || refresh_count == startup_refresh_max-31) begin
               // ensure all rows are closed
               command     <= CMD_PRECHARGE;
               SDRAM_A <= 13'h400;  // all banks
               SDRAM_BA    <= 2'b00;
            end
            if (refresh_count == startup_refresh_max-55 || refresh_count == startup_refresh_max-23) begin
               // these refreshes need to be at least tREF (66ns) apart
               command     <= CMD_AUTO_REFRESH;
            end
            if (refresh_count == startup_refresh_max-47 || refresh_count == startup_refresh_max-15) begin
               command     <= CMD_AUTO_REFRESH;
            end
            if (refresh_count == startup_refresh_max-39 || refresh_count == startup_refresh_max-7) begin
               // Now load the mode register
               command     <= CMD_LOAD_MODE;
               SDRAM_A     <= MODE;
            end

            if (!refresh_count) begin
               state   <= STATE_IDLE;
               refresh_count <= 15'd64; // chip 0 refreshed before the second mode set
            end
         end
         STATE_IDLE_9: begin
            state <= STATE_IDLE_8;
            if (saved_128read) begin
               cas_addr[9:0] <= cas_addr[9:0] + 2'd2;
            end
         end

         STATE_IDLE_8: begin
            state   <= STATE_IDLE_7;
            if (saved_128read) begin
               command <= CMD_READ;
               SDRAM_A <= cas_addr;
            end
         end

         STATE_IDLE_7: begin
            state <= STATE_IDLE_6;
            if (saved_128read) begin
               cas_addr[9:0] <= cas_addr[9:0] + 2'd2;
            end
         end

         STATE_IDLE_6: begin
            state <= STATE_IDLE_5;
            if (saved_128read) begin
               command <= CMD_READ;
               SDRAM_A <= cas_addr;
            end
         end

         STATE_IDLE_5: begin
            state <= STATE_IDLE_4;
            if (saved_128read) begin
               cas_addr[9:0] <= cas_addr[9:0] + 2'd2;
            end
         end

         STATE_IDLE_4: begin
            state <= STATE_IDLE_3;
            if (saved_128read) begin
               command       <= CMD_READ;
               SDRAM_A       <= cas_addr;
               SDRAM_A[10]  <= 1;
               saved_128read <= 0;
            end
         end

         STATE_IDLE_3: begin
            state <= STATE_IDLE_2;
         end

         STATE_IDLE_2: begin
            state <= STATE_IDLE_1;
         end
        STATE_IDLE_1: state <= STATE_IDLE;
        STATE_IDLE: begin
            if (refresh_due) begin
                chip <= 0;
                state <= STATE_RFSH;
                refresh_count <= 0;
            end else if (!calibrated) begin
                chip <= probe_chip;
                saved_addr <= 0;
                saved_wr <= !probe_read;
                saved_be <= 4'hf;
                saved_data[31:0] <= PROBE;
                saved_128read <= 0;
                remaining <= 0;
                probe_read <= 1;
                state <= STATE_ACT;
            end else if (valid) begin
                chip <= address[11];
                saved_addr <= address;
                saved_wr <= writing;
                saved_be <= lanes;
                saved_data <= data;
                saved_128read <= line && !writing;
                remaining <= line ? 3 : 0;
                state <= STATE_ACT;
            end
        end
        STATE_RFSH: begin
            command <= CMD_AUTO_REFRESH;
            state <= STATE_RFSH1;
        end
        STATE_RFSH1: begin
            chip <= 1;
            state <= STATE_RFSH2;
        end
        STATE_RFSH2: begin
            command <= CMD_AUTO_REFRESH;
            state <= STATE_IDLE_7;
        end
        STATE_ACT: begin
            command <= CMD_ACTIVE;
            SDRAM_A <= {saved_addr[26:25],saved_addr[24:14]};
            SDRAM_BA <= saved_addr[13:12];
            cas_addr <= {2'b00,!saved_wr && !saved_128read,saved_addr[10:1]};
            state <= STATE_RCD;
        end
        // AS4C32M16SB-7 tRCD is 21 ns. Two 96 MHz ticks give only 20.83 ns.
        STATE_RCD: state <= STATE_WAIT;
        STATE_WAIT: state <= STATE_RW1;
        STATE_RW1: begin
            SDRAM_A <= cas_addr;
            if (saved_wr) begin
                command <= CMD_WRITE;
                SDRAM_A[12:11] <= ~saved_be[1:0];
                drive <= 1;
                dq_out <= saved_data[15:0];
                state <= STATE_RW2;
            end else begin
                command <= CMD_READ;
                state <= STATE_IDLE_9;
                line_read <= saved_128read;
                data_ready_delay1[FIRST_BEAT] <= !early[chip];
                data_ready_delay1[FIRST_BEAT-1] <= early[chip];
            end
        end
        STATE_RW2: begin
            SDRAM_A[0] <= 1;
            command <= CMD_WRITE;
            drive <= 1;
            dq_out <= saved_data[31:16];
            SDRAM_A[12:11] <= ~saved_be[3:2];
            if (remaining != 0) begin
                cas_addr[9:0] <= cas_addr[9:0] + 2'd2;
                saved_data <= saved_data >> 32;
                remaining <= remaining - 1'b1;
                state <= STATE_RW1;
            end else begin
                state <= STATE_IDLE_3;
                SDRAM_A[10] <= 1;
            end
        end
        default: state <= STATE_STARTUP;
    endcase
    if (init) begin
        state <= STATE_STARTUP;
        refresh_count <= startup_refresh_max - sdram_startup_cycles;
        command <= CMD_NOP;
        chip <= 0;
        SDRAM_A <= 13'h1800;
        SDRAM_BA <= 0;
        calibrated <= 0;
        probe_chip <= 0;
        probe_read <= 0;
        early <= 0;
        data_ready_delay1 <= 0;
        line_read <= 0;
        read_valid <= 0;
        drive <= 0;
        saved_128read <= 0;
    end
end
`ifdef CONS32_QUARTUS
altddio_out
#(
	.extend_oe_disable("OFF"),
	.intended_device_family("Cyclone V"),
	.invert_output("OFF"),
	.lpm_hint("UNUSED"),
	.lpm_type("altddio_out"),
	.oe_reg("UNREGISTERED"),
	.power_up_high("OFF"),
	.width(1)
)
sdramclk_ddr
(
	.datain_h(1'b0),
	.datain_l(1'b1),
	.outclock(clk_pin),
	.dataout(SDRAM_CLK),
	.aclr(1'b0),
	.aset(1'b0),
	.oe(1'b1),
	.outclocken(1'b1),
	.sclr(1'b0),
	.sset(1'b0)
);
`else
assign SDRAM_CLK = ~clk_pin;
`endif
endmodule
