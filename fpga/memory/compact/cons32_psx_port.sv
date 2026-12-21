// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// One ordered CSC slot across related 32/96 MHz clocks. Posted stores
// are committed once the controller owns a stable copy of all beats.
module cons32_psx_port #(parameter integer RAM_BITS=25, SOUND_BITS=22, ROM_BITS=17,
    parameter integer CLEAR_BYTES=(1<<RAM_BITS)+(1<<SOUND_BITS)+(1<<ROM_BITS)) (
    input wire clk_mem, clk_pin, cpu_clk, power_reset, cpu_reset, rom_upload,
    input wire [1:0] age, command,
    input wire [31:0] address, wdata,
    input wire [3:0] lanes,
    input wire burst,
    input wire [95:0] extra_wdata,
    output wire [95:0] extra_rdata,
    output logic initialized,
    output wire ready, error,
    output wire [31:0] rdata,
    input wire aux_valid, aux_write,
    input wire [19:0] aux_word,
    input wire [31:0] aux_data,
    output wire aux_accept, aux_reply,
    output wire [31:0] aux_q,
    output wire SDRAM_CLK, SDRAM_nRAS, SDRAM_nCAS, SDRAM_nWE, SDRAM_nCS,
    output wire [12:0] SDRAM_A,
    output wire [1:0] SDRAM_BA,
    inout wire [15:0] SDRAM_DQ
);
    localparam ROM_START=(1<<RAM_BITS)+(1<<SOUND_BITS);
    logic running, sent, ack, reading, store, line, pending_read;
    logic [31:0] slot_addr;
    logic [127:0] slot_data, reply;
    logic [3:0] slot_be;
    wire busy=sent!=ack;
    wire eligible, start_read, finish_write;
    wire [31:0] masked;
    wire complete=pending_read && slot_addr==address && line==burst && command==1;
    cons32_ram_bus #(.RAM_BITS(RAM_BITS),.ROM_BITS(ROM_BITS),.BUS_AGE(1),.REGISTERED_STORE(1)) endpoint (
        .cpu_clk,.reset(cpu_reset),.hold(1'b0),.initialized,.rom_upload,.external_age(1'b1),
        .age,.command,.address,.memory_data(reply[31:0]),.lanes,.ready(eligible),.error,
        .start_read,.finish_write,.rdata(masked));
    assign ready=error || (!busy && (finish_write || (eligible && complete)));
    assign rdata=masked;
    assign extra_rdata=reply[127:32];
    // The request can become eligible while a previous posted write drains.
    wire fetch=command==1 && (start_read || eligible) && !error && !complete;
    always_ff @(posedge cpu_clk) begin
        if (power_reset) begin
            sent<=0;
            pending_read<=0;
            initialized<=0;
        end else begin
            initialized<=running;
            if (cpu_reset || command!=1 || ready || slot_addr!=address) pending_read<=0;
            if (!busy && (fetch || finish_write)) begin
                sent<=!sent;
                slot_addr<=address;
                slot_be<=lanes;
                slot_data<={extra_wdata,wdata};
                store<=finish_write;
                line<=burst;
                pending_read<=fetch;
            end
        end
    end

    logic [26:0] clear_address;
    logic clearing, pcm_owed, pcm_read;
    // One speculative line. Train only on sequential line reads. A scalar
    // store between reads opens a refill opportunity in a CPU copy.
    // DMA line stores, PCM, ROM and isolated reads never trigger it.
    logic [26:4] predicted, ahead_tag;
    logic [127:0] ahead_data;
    logic trained, predicted_valid, scheduled, refilling, ahead_valid;
    wire guest=running && busy && !reading && !pcm_read && !refilling;
    wire main_line=slot_addr[31:RAM_BITS]==0 && line && !store;
    wire hit=guest && main_line && ahead_valid && slot_addr[26:4]==ahead_tag;
    wire speculate=scheduled && !busy && !aux_valid && !reading && !pcm_read && !refilling;
    wire pcm=running && !reading && !refilling && !pcm_read && aux_valid && (!guest || pcm_owed);
    wire [26:0] guest_byte=slot_addr[31:17]==15'h7fff ?
        27'(ROM_START)+{10'b0,slot_addr[16:0]} : slot_addr[26:0];
    wire [26:0] target=speculate ? {predicted,4'b0} : clearing ? clear_address : pcm ?
        (27'd1<<RAM_BITS)+{5'b0,aux_word,2'b00} : guest_byte;
    wire accepted, read_valid, idle;
    wire [127:0] result;
    assign aux_accept=accepted && pcm;
    assign aux_reply=read_valid && pcm_read;
    assign aux_q=result[31:0];
    cons32_psx96 phy (
        .clk(clk_mem),.clk_pin,.init(power_reset),.valid(clearing || (guest && !hit) || pcm || speculate),
        .writing(clearing || (!speculate && (pcm ? aux_write : store))),
        .line(clearing || speculate || (!pcm && line)),
        .address(target),.data(clearing ? 128'd0 : pcm ? {96'b0,aux_data} : slot_data),
        .lanes(clearing || pcm ? 4'hf : slot_be),.accept(accepted),.idle,.read_valid,.result,
        .SDRAM_CLK,.SDRAM_nRAS,.SDRAM_nCAS,.SDRAM_nWE,.SDRAM_nCS,.SDRAM_A,.SDRAM_BA,.SDRAM_DQ);
    // While a refill is in flight a pending store cannot reach the
    // pins. Invalidate on acceptance, before any subsequent guest read.
    always_ff @(posedge clk_mem) begin
        if (power_reset) begin
            ahead_valid<=0;
            refilling<=0;
            scheduled<=0;
            predicted_valid<=0;
            trained<=0;
        end else begin
            if (accepted && speculate) begin
                ahead_tag<=predicted;
                refilling<=1;
                scheduled<=0;
            end
            if (refilling && read_valid) begin
                refilling<=0;
                ahead_data<=result;
                ahead_valid<=1;
            end
            if (hit || (accepted && guest && !pcm)) begin
                scheduled<=0;
                if (store) begin
                    if (ahead_tag==slot_addr[26:4]) ahead_valid<=0;
                    if (trained && !line && slot_addr[31:RAM_BITS]==0 && predicted!=slot_addr[26:4])
                        scheduled<=1;
                    trained<=0;
                end else begin
                    if (hit) ahead_valid<=0;
                    trained<=main_line && predicted_valid && predicted==slot_addr[26:4] &&
                        !(&slot_addr[10:4]);
                    predicted<=slot_addr[26:4]+1'b1;
                    predicted_valid<=main_line && !(&slot_addr[10:4]);
                end
            end
        end
    end
    always_ff @(posedge clk_mem) begin
        if (power_reset) begin
            ack<=0;
            reading<=0;
            pcm_read<=0;
            pcm_owed<=0;
            clear_address<=0;
            clearing<=1;
            running<=0;
        end else begin
            if (!clearing && idle) running<=1;
            if (read_valid && pcm_read) pcm_read<=0;
            if (read_valid && !pcm_read && !refilling) begin
                reply<=result;
                reading<=0;
                ack<=sent;
            end
            if (!aux_valid || aux_accept) pcm_owed<=0;
            else if (accepted && running) pcm_owed<=1;
            if (hit) begin
                reply<=ahead_data;
                ack<=sent;
            end
            if (accepted && !speculate) begin
                if (clearing) begin
                    if (clear_address==CLEAR_BYTES-16) clearing<=0;
                    clear_address<=clear_address+16;
                end else if (pcm) begin
                    if (!aux_write) pcm_read<=1;
                end else if (store) ack<=sent;
                else begin
                    reading<=1;
                    pcm_read<=0;
                end
            end
        end
    end
endmodule
