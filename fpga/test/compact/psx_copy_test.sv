// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns/1fs
// Same 16 KiB, 64 KiB separation as copy.sh. Feed the adapted PHY
// directly, waiting for each line to return before offering its store.
module psx_copy_test;
    bit mem, init=1, valid, writing;
    wire clk, cs_n, ras_n, cas_n, we_n;
    wire [12:0] a;
    wire [1:0] ba;
    tri [15:0] dq;
    wire initialized=1;
    logic [26:0] address;
    logic [127:0] data;
    wire [127:0] result;
    wire read_valid, idle, accept;
    always #5.208333 mem=!mem;
    bit clk_pin;
    always @(mem) clk_pin<=#1.302 mem;
    cons32_psx96 phy (.clk(mem),.clk_pin,.init,.valid,.writing,.line(1'b1),.address,.data,
        .lanes(4'hf),.accept,.idle,.read_valid,.result,.SDRAM_CLK(clk),
        .SDRAM_nCS(cs_n),.SDRAM_nRAS(ras_n),.SDRAM_nCAS(cas_n),.SDRAM_nWE(we_n),
        .SDRAM_A(a),.SDRAM_BA(ba),.SDRAM_DQ(dq));
    sdram_chip #(.PSX96(1),.CHIP(0),.RAM_BITS(19)) chip0 (.*);
    sdram_chip #(.PSX96(1),.CHIP(1),.RAM_BITS(19)) chip1 (.*);
    int cycles,start,rc,wc,act,rf;
    bit timed;
    always @(posedge mem) cycles++;
    always @(posedge clk) if (timed) begin
        case ({ras_n,cas_n,we_n})
            3'b011: act++;
            3'b101: rc++;
            3'b100: wc++;
            3'b001: rf++;
            default: ;
        endcase
    end
    function automatic logic [127:0] pattern(input int i);
        return {32'hdeadc0de^i,32'h248e10fe+i,32'h1234abcd-i,32'hbfd793d1*i};
    endfunction
    task automatic request(input bit wr,input int addr,input logic [127:0] payload);
        @(negedge mem);
        valid=1;
        address=addr;
        data=payload;
        writing=wr;
        do @(posedge mem); while (!accept);
    endtask
    task automatic fetch(input int addr,input int i);
        request(0,addr,0);
        @(negedge mem);
        valid=0;
        do @(negedge mem); while (!read_valid);
        if (result!==pattern(i)) $fatal(1,"line %h mismatch %h",addr,result);
    endtask
    initial begin
        repeat(5) @(negedge mem);
        init=0;
        for (int i=0;i<1024;i++) request(1,'h30000+16*i,pattern(i));
        @(negedge mem);
        valid=0;
        wait(idle);
        @(posedge mem);
        start=cycles;
        timed=1;
        for (int i=0;i<1024;i++) begin
            fetch('h30000+16*i,i);
            // One register to hold a returned line until write acceptance.
            request(1,'h40000+16*i,result);
        end
        @(negedge mem);
        valid=0;
        wait(idle);
        @(negedge mem);
        timed=0;
        assert(act==2048 && rc==4096 && wc==8192);
        $display("PSX96 16384 bytes in %0d pin clocks, %0d ACT %0d READ %0d WRITE %0d REF",
            cycles-start,act,rc,wc,rf);
        // Scoreboard pass is outside the timed interval.
        for (int i=0;i<1024;i++) fetch('h40000+16*i,i);
        $display("PASS all 1024 dependent line copies at the PHY");
        $finish;
    end
    initial begin #2000000; $fatal(1,"PHY timeout"); end
endmodule
