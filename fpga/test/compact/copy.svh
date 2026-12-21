// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Count payload once. List timing spans the first and last commits.
// A word-equivalent counter lets the same bench run with scalar RAM.
int transactions,units,first,last,now,prev_grant,max_gap;
int wide_reads,wide_writes,hit_replies,deferred_requests;
int cpu_wait,peak_cpu_wait,completed[2];
int contested,first_lead;
bit last_pick;
`ifndef SCALAR72
// Synthetic read stream on the staged PCM port. One 32-bit sample word
// every 90 memory clocks, just above 24 words per 44.1 kHz output tick.
bit pcm_stress,pcm_inject,pcm_pending;
int pcm_phase,pcm_wait,pcm_max,pcm_checked;
always @(posedge clk_mem) if (pcm_stress && !machine.reset) begin
    assert(!machine.pcm_valid);
    if (transactions && units<required) begin
        if (pcm_phase==0) begin
            assert(!pcm_pending);
            pcm_inject<=1;
            pcm_pending<=1;
            pcm_wait<=0;
        end
        pcm_phase<=pcm_phase==89 ? 0 : pcm_phase+1;
    end
    if (pcm_pending) begin
        pcm_wait<=pcm_wait+1;
        assert(pcm_wait<90);
        if (machine.pcm_accept) begin
            assert(pcm_inject);
            pcm_inject<=0;
        end
        if (machine.pcm_reply) begin
            assert(!pcm_inject && machine.pcm_rdata==32'h13572468);
            pcm_pending<=0;
            pcm_checked<=pcm_checked+1;
            if (pcm_wait+1>pcm_max) pcm_max<=pcm_wait+1;
        end
    end
end
`endif
// A shared grant gap includes the previous transfer. Also measure
// how long a pending list waits when neither list owns a transaction.
int unserved,peak_unserved,read_busy,write_busy,to_write,to_read,offered,snoop_ticks;
bit measuring;

wire hs,vs,de;
wire [23:0] rgb;
bit video_clk;
always #19.53125 video_clk=!video_clk;
int ticks,loads,stores,rc,wc,act,rf;
bit tracking,finished;
reg [7:0] code[0:511];
int banks,count,required;
bit swapped, skew;
function automatic int src_of(input int bank);
    return 'h30000+bank*'h20000+(swapped || skew ? 'h7f4 : 0);
endfunction
function automatic int dst_of(input int bank);
    return src_of(bank)+'h10000+(skew ? 4 : 0);
endfunction
task automatic put(input int a,input int v); poke(a,v[15:0]);poke(a+2,v[31:16]);endtask
int src,dst,words;
function automatic int indexof(input int a);
    return ((a>>12)<<10)|((a>>1)&1023);
endfunction
task automatic poke(input int a,input logic [15:0] v);
    if(a[11]) chip1.memory[indexof(a)]=v;
    else chip0.memory[indexof(a)]=v;
endtask
function automatic logic [15:0] peek(input int a);
    return a[11]?chip1.memory[indexof(a)]:chip0.memory[indexof(a)];
endfunction
function automatic logic [31:0] pattern(input int i);
    return (32'had4cc742 ^ (i*32'h9e3779b9));
endfunction
initial begin
    int fd,n;
    string name,micro,tag;
    scaler_rev='0;
    if (!$value$plusargs("micro=%s",micro)) $fatal;
    if (!$value$plusargs("code=%s",name)) $fatal;
    if (!$value$plusargs("log=%s",tag)) $fatal;
    if (!$value$plusargs("src=%d",src)) $fatal;
    if (!$value$plusargs("dst=%d",dst)) $fatal;
    if (!$value$plusargs("words=%d",words)) $fatal;
    fd=$fopen(micro,"rb");
    if (!fd || $fread(bytes,fd)!=34824) $fatal;
    $fclose(fd);
    fd=$fopen(name,"rb");
    if (!fd) $fatal;
    n=$fread(code,fd);
    $fclose(fd);
    repeat(3) @(posedge cpu_clk);
    @(negedge clk_mem);
    cold=0;
    wait(initialized);
    @(negedge cpu_clk);
    for(int i=0;i<n;i+=2) poke(i,{code[i+1],code[i]});
    for(int i=0;i<words;i++) begin
        poke(src+4*i,16'(pattern(i)));
        poke(src+4*i+2,16'(pattern(i)>>16));
        poke(dst+4*i,16'hdead);
        poke(dst+4*i+2,16'hbeef);
    end
    if(!$value$plusargs("banks=%d",banks)) $fatal;
    swapped=$test$plusargs("swap");
    skew=$test$plusargs("skew");
    count=swapped || skew ? 17 : 4096;
    required=banks*(8+2*count);
    for(int b=0;b<banks;b++) begin
        int l,d,s,z;
        l='h1000+b*64; d=l+16;
        s=src_of(b); z=dst_of(b);
        put(l,'h30000000);put(l+4,0);put(l+8,0);put(l+12,0);
        put(d,swapped ? z : s);put(d+4,swapped ? s : z);put(d+8,count);put(d+12,swapped);
        put(z-4,32'hfedc1234); put(z+count*4,32'h6754abcd);
        for(int k=0;k<count;k++) begin put(s+k*4,pattern(k+11+b));put(z+k*4,0);end
    end
`ifndef SCALAR72
    pcm_stress=$test$plusargs("pcm");
    if (pcm_stress) put('h1000000,32'h13572468);
`endif
    upload(34824);
    assert(loaded);
    if($test$plusargs("solo")) begin wait(units==required); finished=1; end else wait(finished);
    repeat(20) @(negedge cpu_clk);
    for(int i=0;i<words;i++) begin
        if ({peek(dst+4*i+2),peek(dst+4*i)}!==pattern(i)) $fatal(1,"wrong word %0d",i);
        if ({peek(src+4*i+2),peek(src+4*i)}!==pattern(i)) $fatal(1,"changed src word %0d",i);
    end
    assert(loads==words && stores==words);
    for(int b=0;b<banks;b++) begin
        int z;
        z=dst_of(b);
        assert({peek(z-2),peek(z-4)}==32'hfedc1234);
        assert({peek(z+count*4+2),peek(z+count*4)}==32'h6754abcd);
        for(int k=0;k<count;k++)
            if({peek(z+k*4+2),peek(z+k*4)}!==pattern(k+11+b)) $fatal(1,"bad DMA %d word %d",b,k);
    end
    assert(units==required);
`ifndef SCALAR72
    if (pcm_stress) begin
        assert(!pcm_pending && pcm_checked>500);
        $display("PCM samples=%0d max_mem_clocks=%0d",pcm_checked,pcm_max);
    end
    if (banks==2) begin
        assert(contested>2000);
        $display("TURN %s both_pending=%0d initial_line_lead=%0d",tag,contested,first_lead);
    end
    $display("COPY %s overlap_hits=%0d deferred=%0d ",
        tag,hit_replies,deferred_requests,
        "max_cpu_response=%0d",
        peak_cpu_wait);
    assert(transactions==required-7*wide_writes);
    for (int b=0;b<banks;b++) assert(completed[b]==(skew ? 0 : swapped ? 3 : 1024));
    assert(wide_reads==wide_writes);
    assert(wide_reads==banks*(skew ? 0 : swapped ? 3 : 1024));
`endif
    $display("PASS %s CPU=%0d list=%0d commits=%0d max_gap=%0d ",
        tag,ticks,last-first,transactions,max_gap,
        "line_R=%0d line_W=%0d ACT=%0d RD=%0d WR=%0d REF=%0d",
        wide_reads,wide_writes,act,rc,wc,rf);
    $display("TIMING %s shared_wait=%0d read=%0d to_write=%0d write=%0d snoop=%0d to_read=%0d",
        tag,peak_unserved,read_busy,to_write,write_busy,snoop_ticks,to_read);
    $finish;
end
initial begin
    repeat(850000) @(posedge cpu_clk);
    $fatal(1,"timeout upc %h iraddr %h",machine.soc.cpu.pc,machine.soc.cpu.ir_address);
end

`define C machine.soc.cpu
`define A machine.csc

`ifdef SCALAR72
wire grant=`A.state==1 /* DRAIN */ && `A.active && machine.cpu_cmd==0 && `A.list_cmd[`A.pick]!=0;
`else
wire grant=`A.list_grant;
`endif
always @(posedge cpu_clk) if (!machine.reset && !finished) begin
    now++;
    if (!`A.list_pending || grant || (`A.from_list && `A.drain)) unserved=0;
    else begin
        unserved++;
        if (unserved>peak_unserved) peak_unserved=unserved;
    end
    if(grant) begin
        offered=now;
        if (banks==1 && `A.list_addr[`A.pick]>='h30000) begin
            measuring=1;
            if (`A.list_cmd[`A.pick]==2) to_write+=now-last;
            else if (units>6) to_read+=now-last;
        end else measuring=0;
        if(prev_grant!=0 && now-prev_grant>max_gap) max_gap=now-prev_grant;
        prev_grant=now;
    end
`ifndef SCALAR72
    assert(!(`A.cpu_done && `A.cpu_snoop_valid));
    if (`A.cpu_done) cpu_wait=0;
    else if (`A.cpu_accept || cpu_wait!=0) begin
        cpu_wait++;
        if (cpu_wait>peak_cpu_wait) peak_cpu_wait=cpu_wait;
    end
    // The CPU starts each list separately. Check actual contention,
    // including header and descriptor fetches before both reach COPY.
    if (grant) begin
        if (`A.list_cmd[0]!=0 && `A.list_cmd[1]!=0) begin
            if (prev_grant!=0) assert(`A.pick!=last_pick);
            if (!contested) first_lead=completed[0]-completed[1];
            contested++;
        end
        last_pick=`A.pick;
    end
    if (`A.hit_reply) hit_replies++;
    if (`A.copy_done && `A.deferred) deferred_requests++;
    if (`A.copy_mem && `A.mem_done) begin
        assert(`A.mem_burst && !`A.mem_fault);
        if (`A.mem_write) begin
            wide_writes++;
            if (measuring) write_busy+=now-offered;
        end else begin
            wide_reads++;
            if (measuring) read_busy+=now-offered;
        end
        offered=now;
    end
`endif
    if (`A.seq_done) begin
`ifndef SCALAR72
        if (`A.copy_done) begin
            assert(!`A.copy_failed && `A.cpu_snoop_valid);
            completed[`A.owner==2]++;
            if (measuring) snoop_ticks+=now-offered;
        end else
`endif
        if (measuring) begin
            if (`A.store) write_busy+=now-offered;
            else read_busy+=now-offered;
        end
        if (!transactions) first=now;
        last=now;
        transactions++;
`ifdef SCALAR72
        units++;
`else
        units+=`A.copy_done ? 8 : 1;
`endif
    end
    if(phase==3 || phase==4 || machine.cpu_fault || machine.cpu_reason!=0)
        $fatal(1,"bad cpu phase %d pc=%h fault %d reason %d",
            phase,`C.ir_address,machine.cpu_fault,machine.cpu_reason);
    if(`C.ir==8'h3e) tracking=1;
    if(tracking && `C.ir!=8'h3e)begin
        tracking=0;
        finished=1;
    end
    if(tracking) begin
        ticks++;
        if (`C.own_done && `C.bus_command==1) begin
            assert(`C.bus_addr==src+loads*4 && `C.bus_rdata==pattern(loads));
            loads++;
        end
        if (`C.own_done && `C.bus_command==2) begin
            assert(`C.bus_addr==dst+stores*4 && `C.bus_wdata==pattern(stores));
            stores++;
        end
    end
end


always @(posedge clk) if ((tracking || (transactions && units<required)) && !finished) begin
    case ({ras_n,cas_n,we_n})
        3'b011: act++;
        3'b101: rc++;
        3'b100: wc++;
        3'b001: rf++;
        default: ;
    endcase
end
