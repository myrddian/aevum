// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Observer only. Count accepted physical CPU requests, including later
// discarded prefetches. Windows can cut across an in-flight transaction.
`define U machine.soc.cpu
`define B machine.csc
longint pt, micro_ops, native_ops, fetch_wait, data_wait, compute_wait, idle_wait, other_wait;
longint local_stores, local_bytes, dirty_evictions, dirty_probes;
longint local_reads, ir_req, dr_req, wr_req, wr_bytes, io_req, ir_hit, dr_hit, rd_pin, wr_pin;
longint dma_mem, demand, ahead, pcm, ir_stall_mem, dr_stall_mem, fetch_conflict, mem_busy, overlaps, posted;
longint discard, stack_access, data_issue, io_wait, read_wait, write_wait, response_wait;
// Capture is a CPU pipeline clock, even if a previous eviction just completed.
`ifdef CONS32_SPLIT_NATIVE
wire capture_response=`U.BUFFERED && (`U.data_hit || `U.store_hit ||
    (`U.own_done && !`U.failed && `U.bus_command==1));
`else
wire capture_response=0;
`endif
// Charge instruction work to the current IR. Dispatch selects the next IR
// on this edge. Fetch waits have no executing opcode and stay separate.
longint by_op[256], by_micro[256], by_data[256], by_fast[256];
bit tag_fetch;
integer peak_live, local_trace;
longint fast_ops, launched_mul, launched_div, concurrent, blocked_pipe;
int report_every,stop_after;
initial begin
    if (!$value$plusargs("report=%d",report_every)) report_every=500000;
    if (!$value$plusargs("stop=%d",stop_after)) stop_after=0;
end
wire prof_on=!machine.reset && !machine.parked;
wire prof_fetch=machine.soc.inflight || `U.fetching;
wire prof_hit=(`B.fast_ram && `B.fast_hit) || (`B.state==2 && !`B.from_list &&
    `B.cmd==1 && !`B.bad && `B.reject==0 && `B.target==4 && `B.hit_ram);
always @(posedge clk) if (prof_on) begin
    if ({ras_n,cas_n,we_n}==3'b101) rd_pin+=4; // BL2
    if ({ras_n,cas_n,we_n}==3'b100) wr_pin+=2; // BL1
end
always @(posedge clk_mem) if (prof_on && machine.ram.accepted) begin
    if (machine.ram.speculate) ahead++;
    else if (machine.ram.pcm) pcm++;
    else if (machine.ram.store) posted++;
    else demand++;
end
task automatic profile_report;
    assert(data_wait==response_wait+data_issue+fetch_conflict+io_wait+write_wait+read_wait);
    assert(pt==micro_ops+fast_ops+blocked_pipe+fetch_wait+data_wait+compute_wait+idle_wait+other_wait);
    $display("RUN t=%0d pc=%x native=%0d micro=%0d fetchwait=%0d datawait=%0d compute=%0d idle=%0d other=%0d",
        pt,`U.npc,native_ops,micro_ops,fetch_wait,data_wait,compute_wait,idle_wait,other_wait);
    $display("PIPE fast=%0d mul=%0d div=%0d overlap=%0d blocked=%0d",
        fast_ops,launched_mul,launched_div,concurrent,blocked_pipe);
    $display("BUS ir=%0d ihit=%0d dr=%0d dhit=%0d wr=%0d bytes=%0d ",
        ir_req,ir_hit,dr_req,dr_hit,wr_req,wr_bytes,
        "io=%0d stack=%0d discard=%0d dma=%0d local_reads=%0d",
        io_req,stack_access,discard,dma_mem,local_reads);
    $display("CACHE stores=%0d store_bytes=%0d evictions=%0d forwarded=%0d",
        local_stores,local_bytes,dirty_evictions,dirty_probes);
    $display("PIN read=%0d write=%0d demand=%0d ahead=%0d pcm=%0d posted=%0d",
        rd_pin,wr_pin,demand,ahead,pcm,posted);
    $display("RESPONSE clocks=%0d",response_wait);
    $display("WAIT imem=%0d dmem=%0d conflict=%0d busy=%0d hidden=%0d issue=%0d read=%0d write=%0d mmio=%0d",
        ir_stall_mem,dr_stall_mem,fetch_conflict,mem_busy,overlaps,data_issue,read_wait,write_wait,io_wait);
    if ($test$plusargs("opcounts")) begin
        $display("DEPTH peak=%0d",peak_live);
        for (int i=0; i<256; i++)
            if (by_op[i]!=0)
                $display("OP %02x count=%0d micro=%0d data=%0d fast=%0d",
                    i, by_op[i], by_micro[i], by_data[i], by_fast[i]);
    end
    $fflush();
endtask
always @(posedge cpu_clk) if (prof_on && phase!=3 && phase!=4) begin
    pt++;
    if (`U.live>peak_live) peak_live=`U.live;
    if ($test$plusargs("trace_ldl") && `U.ir==8'h32 && local_trace<6) begin
        $display("LDL t=%0d u=%x issue=%b accept=%b hit=%b done=%b retire=%b addr=%08x",
            `U.clocks,`U.pc,`U.start_own,`B.cpu_accept,`B.fast_ram && `B.fast_hit,
            `U.own_done,`U.retire,machine.cpu_addr);
        if (`U.retire && `U.native_step) local_trace++;
    end
    if (`U.store_hit) begin
        local_stores++;
        local_bytes+=`U.mem==4 ? 1 : 4;
    end
    if (`U.evicting && `U.bus_done && !`U.failed) dirty_evictions++;
    if (`B.list_grant) begin
        if (`B.list_burst[`B.pick]) dirty_probes+=$countones(machine.cpu_probe_mask);
        else if (`B.list_cmd[`B.pick]==1 && machine.cpu_probe_mask[machine.cpu_snoop_addr[3:2]]) dirty_probes++;
    end
    if (`U.data_hit) begin
        assert(!`U.retire && !`U.start_own && !`U.own_done);
        local_reads++;
    end
    if (`U.admitted) begin
        native_ops++;
        by_op[`U.native_index[7:0]]++;
    end
    if (`U.retire) begin
        micro_ops++;
        by_micro[`U.ir]++;
        if (`U.fetching) overlaps++;
`ifdef CONS32_SPLIT_NATIVE
    end else if (`U.pipe_issued) begin
        fast_ops++;
        by_fast[`U.ir]++;
        if (`U.integrated.pipe.divide) launched_div++;
        if (`U.integrated.pipe.product) launched_mul++;
        if (!`U.integrated.pipe.empty) concurrent++;
    end else if (`U.pipe_busy && !`U.waiting) begin
        blocked_pipe++;
`endif
    end else if (`U.waiting) begin
        fetch_wait++;
        if (`B.mem_req) ir_stall_mem++;
    end else if (`U.phase==7) idle_wait++;
    else if (`U.executing && `U.await_operand) compute_wait++;
    else if (capture_response) begin
        response_wait++;
        data_wait++;
        by_data[`U.ir]++;
    end else if (`U.executing && `U.own_needed && !`U.own_done) begin
        data_wait++;
        by_data[`U.ir]++;
        if (`B.mem_req) dr_stall_mem++;
        if (`U.start_own) data_issue++;
        else if (`U.fetching) fetch_conflict++;
        else if (`U.bus_addr[31:24]!=0) io_wait++;
        else if (`U.bus_command==2) write_wait++;
        else read_wait++;
    end else other_wait++;
    if (`B.mem_req) begin
        mem_busy++;
        if (`B.from_list && `B.mem_done) dma_mem++;
    end
    if (machine.cpu_done && tag_fetch && !`U.prefetch_done) discard++;
    if (prof_hit || `B.hit_reply) begin
        if (`B.fast_ram ? prof_fetch : tag_fetch) ir_hit++; else dr_hit++;
    end
    if (`B.cpu_accept) begin
        tag_fetch=prof_fetch;
        if (machine.cpu_addr[31:24]!=0) io_req++;
        else if (machine.cpu_cmd==2) begin
            wr_req++;
            wr_bytes+=$countones(machine.cpu_lanes);
        end else if (prof_fetch) ir_req++;
        else dr_req++;
        if (!prof_fetch && (`U.rpush || `U.rpop)) stack_access++;
    end
    if (pt%report_every==0 || pt==stop_after) profile_report();
    if (pt==stop_after) $finish;
end
`undef U
`undef B
