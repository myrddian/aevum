// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
`timescale 1ns/1fs
module psx_test #(parameter bit FULL=0, parameter integer RAM_BITS=FULL ? 25 : 15);
    localparam SOUND_BITS=FULL ? 22 : 12;
    localparam ROM_BITS=FULL ? 17 : 10;
    localparam BYTES=(1<<RAM_BITS)+(1<<SOUND_BITS)+(1<<ROM_BITS);
    bit clk_mem, cpu_clk, power_reset=1, cpu_reset, rom_upload, burst;
    bit clk_pin;
    always @(clk_mem) clk_pin<=#1.302 clk_mem;
    initial begin
        #5.208333;
        forever begin
            clk_mem=1; #5.208333; clk_mem=0; #5.208334;
            clk_mem=1; #5.208333; clk_mem=0; #5.208333;
            clk_mem=1; #5.208334; clk_mem=0; #5.208333;
        end
    end
    initial begin #5.208333; forever begin cpu_clk=1; #15.625; cpu_clk=0; #15.625; end end
    bit [1:0] command,age;
    bit [31:0] address,wdata;
    bit [3:0] lanes;
    bit [95:0] extra_wdata;
    wire [95:0] extra_rdata;
    wire [31:0] rdata;
    wire initialized, ready, error, clk, cs_n, ras_n, cas_n, we_n;
    wire [12:0] a;
    wire [1:0] ba;
    tri [15:0] dq;
    bit aux_valid, aux_write;
    bit [19:0] aux_word;
    bit [31:0] aux_data;
    wire aux_accept,aux_reply;
    wire [31:0] aux_q;
    cons32_psx_port #(.RAM_BITS(RAM_BITS),.SOUND_BITS(SOUND_BITS),.ROM_BITS(ROM_BITS)) dut (
        .*,.SDRAM_CLK(clk),.SDRAM_nCS(cs_n),.SDRAM_nRAS(ras_n),.SDRAM_nCAS(cas_n),
        .SDRAM_nWE(we_n),.SDRAM_A(a),.SDRAM_BA(ba),.SDRAM_DQ(dq));
    sdram_chip #(.PSX96(1),.CHIP(0),.RAM_BITS(RAM_BITS+1)) chip0 (.*);
    sdram_chip #(.PSX96(1),.CHIP(1),.RAM_BITS(RAM_BITS+1)) chip1 (.*);
    // No training traffic may be visible to the CSC or PCM client.
    always @(posedge clk_mem) if (!power_reset && !initialized) begin
        assert(!dut.read_valid && !aux_reply && !aux_accept);
        if (dut.accepted) assert(dut.clearing);
    end
    int reads,writes,pcm,lost,hits;
    always @(posedge clk_mem) if (dut.hit) hits++;
    always @(posedge clk_mem) if(initialized && aux_valid && dut.accepted) begin
        if(aux_accept) begin pcm++; lost=0; end
        else begin lost++; assert(lost<=1); end
    end
    always @(posedge cpu_clk)
        if(!command || ready) age<=0; else if(age!=3) age<=age+1;
    task automatic access(input bit wr, wide, input int addr,
        input logic [127:0] value,input bit [3:0] mask=15,input bit bad=0);
        @(negedge cpu_clk);
        command=wr?2:1; address=addr; burst=wide; lanes=mask; {extra_wdata,wdata}=value;
        do @(posedge cpu_clk); while(!ready);
        assert(error==bad);
        if (!wr && !bad) begin
            if(rdata!==value[31:0] || (wide && extra_rdata!==value[127:32]))
                $fatal(1,"address %h received %h expected %h",addr,{extra_rdata,rdata},value);
            reads++;
        end else if (!bad) writes++;
        @(negedge cpu_clk); command=0;
    endtask
    task automatic sample(input bit wr, input logic [19:0] index, input int value);
        @(negedge clk_mem);
        aux_valid=1; aux_write=wr; aux_word=index; aux_data=value;
        do @(posedge clk_mem); while(!aux_accept);
        @(negedge clk_mem); aux_valid=0;
        if (!wr) begin
            do @(posedge clk_mem); while(!aux_reply);
            assert(aux_q==value);
        end
    endtask
    localparam [127:0] PAT=128'hfedcba98_1234abcd_cafe5678_248e10fe;
    task automatic check_partitions;
        // Distinguish all sixteen former 256 KiB windows on both chips.
        for (int i=0;i<16;i++) begin
            sample(1,i<<16,32'h50000000+i);
            sample(1,(i<<16)+65535,32'ha0000000+i);
        end
        for (int i=0;i<16;i++) begin
            sample(0,i<<16,32'h50000000+i);
            sample(0,(i<<16)+65535,32'ha0000000+i);
        end
        access(0,0,0,32'h24661088);
        access(0,1,(1<<RAM_BITS)-16,PAT);
        access(0,0,32'hfffe0000,32'h9988ccdd);
        access(0,0,32'hfffe0000+(1<<ROM_BITS)-4,32'h00ccaaff);
    endtask
    initial begin
        repeat(4) @(negedge cpu_clk);
        power_reset=0;
        wait(initialized);
        assert(chip0.cold_words+chip1.cold_words==BYTES/4);
        assert(chip0.probe_beats==2 && chip1.probe_beats==2);
        access(0,1,0,0);
        access(0,1,2048,0);
        // The exact eight beats lost on the 85d board after CPU eviction.
        access(1,1,0,128'h21072106210521042103210221012100);
        access(0,1,0,128'h21072106210521042103210221012100);
        for(int i=0;i<16;i++) begin
            access(1,1,i*2048+2032,PAT+i);
            access(0,1,i*2048+2032,PAT+i);
        end
        access(1,1,0,PAT);
        access(1,0,0,32'h55667788,5);
        access(0,0,0,32'h24661088);
        access(0,0,4,32'hcafe5678);
        access(0,1,0,{PAT[127:32],32'h24661088});
        access(1,0,32'hfffe0000,0,15,1);
        rom_upload=1;
        access(1,0,32'hfffe0000,32'h9988ccdd);
        rom_upload=0;
        access(0,0,32'hfffe0000,32'h9988ccdd);
        access(0,0,1<<RAM_BITS,0,15,1);
        if (RAM_BITS==25) begin
            access(1,1,32'h01000000,~PAT);
            access(0,1,0,{PAT[127:32],32'h24661088});
            access(0,1,32'h01000000,~PAT);
        end
        access(1,1,(1<<RAM_BITS)-16,PAT);
        access(0,1,(1<<RAM_BITS)-16,PAT);
        rom_upload=1;
        access(1,0,32'hfffe0000+(1<<ROM_BITS)-4,32'h00ccaaff);
        rom_upload=0;
        access(0,0,32'hfffe0000+(1<<ROM_BITS)-4,32'h00ccaaff);
        // Consume a speculative line, then overwrite the next prediction
        // with a masked store. A late refill must never undo that store.
        access(1,1,64,PAT);
        access(1,1,80,PAT+1);
        access(1,1,96,PAT+2);
        access(1,1,112,PAT);
        access(0,1,64,PAT);
        access(0,1,80,PAT+1);
        access(1,0,16384,123);
        repeat(20) @(negedge cpu_clk);
        access(0,1,96,PAT+2);
        assert(hits==1);
        access(1,0,16388,456);
        access(1,0,112,32'h00000055,1);
        access(0,1,112,{PAT[127:8],8'h55});
        // An unconsumed read must drain without becoming the next reply.
        @(negedge cpu_clk);
        address=64; command=1; lanes=15; burst=1;
        @(negedge cpu_clk);
        command=0;
        access(0,1,80,PAT+1);
        fork
            begin
                for(int i=0;i<80;i++) begin
                    access(1,1,16,PAT+i);
                    access(0,1,16,PAT+i);
                end
            end
            begin
                for(int i=0;i<80;i++) begin
                    @(negedge clk_mem);
                    aux_valid=1; aux_word=i; aux_data=32'h1234abcd+i; aux_write=1;
                    do @(posedge clk_mem); while(!aux_accept);
                    @(negedge clk_mem); aux_write=0;
                    do @(posedge clk_mem); while(!aux_accept);
                    @(negedge clk_mem); aux_valid=0;
                    do @(posedge clk_mem); while(!aux_reply);
                    assert(aux_q==aux_data);
                end
            end
        join
        assert(pcm==160);
        if (FULL) check_partitions();
        $display("PASS checked %0d cold-clear bytes",BYTES);
        $display("PASS PSX96 pin model reads=%d writes=%d PCM=%d ",
            reads,writes,pcm,
            "refresh_gap=%d/%d",
            chip0.max_refresh_gap,chip1.max_refresh_gap);
        $finish;
    end
    initial begin repeat(FULL ? BYTES+2000000 : 200000) @(posedge clk_mem); $fatal(1,"timeout"); end
endmodule
