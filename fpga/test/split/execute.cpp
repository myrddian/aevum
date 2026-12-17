// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Vsplit_test.h"
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <random>
#include <vector>

extern "C" uint64_t split_reference(unsigned, uint32_t, uint32_t, uint32_t);

struct Op {
    unsigned op, dst, lhs = 0, rhs = 0;
    uint32_t imm = 0;
};
struct Result {
    unsigned dst;
    uint32_t value;
    unsigned flags, fault;
};

static Op lit(unsigned dst, uint32_t value) { return {1, dst, 0, 0, value}; }
static void check(bool ok, const char *what, unsigned edge)
{
    if (!ok) {
        std::fprintf(stderr, "split seed 75 edge %u: %s\n", edge, what);
        std::abort();
    }
}

#include "guard_tests.h"

class Driver {
    Vsplit_test v;
    std::array<uint32_t,64> committed{}, issued{};
    std::deque<Result> pending;
    bool poison = false, holding = false;
    Result held{};
    unsigned commits = 0, faults = 0, stalled = 0;
    std::mt19937 rng{75};

    void accept(Op q)
    {
        if (poison) return;
        uint64_t expected = split_reference(q.op, issued[q.lhs], issued[q.rhs], q.imm);
        unsigned fault = expected >> 36;
        pending.push_back({q.dst, uint32_t(expected), unsigned((expected >> 32) & 7), fault});
        if (fault) poison = true;
        else issued[q.dst] = uint32_t(expected);
    }

    void verify()
    {
        check(!pending.empty(), "unexpected response", cycle);
        auto e = pending.front();
        if (e.fault != v.out_fault || e.dst != v.out_dst ||
            (!e.fault && (e.value != v.out_value || e.flags != v.out_flags))) {
            std::fprintf(stderr,"slot %u want %08x/%u/%u got slot %u %08x/%u/%u\n",
                e.dst,e.value,e.flags,e.fault,v.out_dst,v.out_value,v.out_flags,v.out_fault);
            check(false,"retirement mismatch",cycle);
        }
        if (!v.out_ready) {
            held = {v.out_dst,v.out_value,v.out_flags,v.out_fault};
            holding = true;
            stalled++;
            return;
        }
        holding = false;
        pending.pop_front();
        if (e.fault) {
            check(pending.empty(),"younger operation survived trap",cycle);
            faults++;
            poison = false;
            issued = committed;
        } else committed[e.dst] = e.value;
        if (record) retired.push_back(cycle);
        commits++;
    }

public:
    unsigned cycle = 0, coincident = 0;
    std::vector<unsigned> started, retired, mul_results, div_results, short_results;
    bool record = false;
    bool tick(const Op *req, bool ready = true, bool flush = false, bool reset = false)
    {
        v.clk = 0;
        v.reset = reset;
        v.flush = flush;
        v.in_valid = req != nullptr;
        v.out_ready = ready;
        if (req) {
            v.op = req->op;
            v.dst = req->dst;
            v.lhs = req->lhs;
            v.rhs = req->rhs;
            v.imm = req->imm;
        }
        v.eval();
        bool take = v.in_ready && v.in_valid;
        if (reset || flush) {
            check(!take && !v.out_valid && !v.launch,"transfer on clear",cycle);
            pending.clear();
            poison = false;
            holding = false;
            if (reset) committed.fill(0);
            issued = committed;
        } else {
            if (holding)
                check(v.out_valid && v.out_dst == held.dst && v.out_value == held.value &&
                      v.out_fault == held.fault && v.out_flags == held.flags,"unstable reply",cycle);
            if (v.out_valid) verify();
            if (take) accept(*req);
            if (record) {
                if (v.launch) started.push_back(cycle);
                if (v.short_done) short_results.push_back(cycle);
                if (v.mul_done) mul_results.push_back(cycle);
                if (v.div_done) div_results.push_back(cycle);
            }
            if (v.short_done && v.mul_done && v.div_done) coincident++;
        }
        v.clk = 1;
        v.eval();
        cycle++;
        return take;
    }

    void run(const std::vector<Op> &program, bool random_waits = false)
    {
        size_t i = 0;
        unsigned deadline = cycle + 80 * (program.size() + 2);
        while (i < program.size() || !v.empty) {
            check(cycle < deadline, "timeout", cycle);
            const Op *q = i < program.size() ? &program[i] : nullptr;
            if (tick(q, !random_waits || rng()%4 != 0)) i++;
        }
        check(pending.empty(),"lost result",cycle);
    }

    void trace(const std::vector<Op> &p)
    {
        started.clear();
        retired.clear();
        mul_results.clear();
        short_results.clear();
        div_results.clear();
        record = true;
        run(p);
        record = false;
    }

    void init()
    {
        tick(nullptr,true,false,true);
        std::vector<Op> p;
        for (unsigned i=0;i<64;i++) p.push_back(lit(i,i+1));
        run(p);
        run({lit(0,100),lit(1,3),lit(62,0)});
    }

    void performance()
    {
        for (unsigned op : {2u,11u,16u,22u}) {
            std::vector<Op> p(256,Op{op,10,0,1});
            if (op==2) for (auto &q:p) q.lhs=10;
            unsigned first=cycle;
            trace(p);
            unsigned latency=retired[0]-started[0];
            unsigned interval=op==16 ? 19 : 1;
            check(latency==(op==16 ? 20 : op==11 ? 3 : 1),"latency",cycle);
            check(retired.size()==p.size() && started.size()==p.size(),"missing operation",cycle);
            for (size_t i=1;i<p.size();i++)
                check(retired[i]-retired[i-1]==interval,"initiation interval",cycle);
            std::printf("PASS op=%u launch-to-commit=%u interval=%u 256 ops=%u clocks with fill and drain\n",
                        op,latency,interval,cycle-first);
        }
    }

    void overlaps()
    {
        trace({{18,2,0,1},{2,3,0,1},{11,4,3,1},{6,5,4,3},{2,6,2,1}});
        unsigned t=started[0];
        check(started[1]==t+1 && started[2]==t+2 && started[3]==t+5,"independent work",cycle);
        check(mul_results[0]==t+4 && div_results[0]==t+19 && started[4]==t+20,"forwarding",cycle);
        for (unsigned i=0;i<5;i++) check(retired[i]==t+20+i,"commit order",cycle);
        std::puts("PASS DIV@0 ADD@1 MUL@2 XOR@5 dependent ADD@20, ordered commits 20..24");
        trace({{18,2,0,1},{2,7,2,0}});
        check(started[1]==started[0]+20,"divide dependency",cycle);
        trace({{18,2,0,1},lit(2,9),{2,3,2,1},{2,4,3,2}});
        check(started[3]==started[0]+3,"youngest writer",cycle);
        Op div={18,2,0,1}, mul={11,3,0,1}, add={2,4,0,1};
        tick(&div);
        for (unsigned i=1;i<17;i++) tick(nullptr);
        tick(&mul);
        tick(nullptr);
        tick(&add);
        run({});
        check(coincident==1,"triple completion",cycle);
        std::puts("PASS youngest writer, true dependency, simultaneous ALU/MULT/DIV completion");
    }

    void disruptions()
    {
        unsigned before=faults;
        for (unsigned op=16;op<=19;op++) {
            run({{11,0,0,1},{op,0,0,62},lit(1,999),lit(0,999)},true);
            run({{2,9,0,1}});
        }
        check(faults==before+4,"divide by zero",cycle);
        for (unsigned age=0;age<26;age++) {
            Op q={16,1,0,1}, m={11,0,1,1};
            tick(&q,false);
            tick(&m,false);
            for (unsigned i=0;i<age;i++) tick(nullptr,false);
            tick(&m,true,true);
            run({{2,9,0,1}});
        }
        std::puts("PASS all four zero traps, preserved operands, flush at 26 offsets under backpressure");
    }

    void boundaries()
    {
        gate g{};
        init();
        Op div={18,2,0,1};
        Op add={2,3,0,1};
        check(tick(&div) && tick(&add),"launch before fence",cycle);
        unsigned old=commits;
        check(gate_start(&g,{0x120,0x122,0xf005a004,WRITE_WORD,false}),"hold MMIO",cycle);
        for (unsigned i=0;i<32;i++) {
            check(!v.empty && !gate_switch(&g,v.empty),"undrained switch",cycle);
            gate_tick(&g,v.empty,false);
            tick(nullptr,false);
            check(g.transactions==0,"younger device store escaped",cycle);
        }
        while (!v.empty) {
            gate_tick(&g,v.empty,false);
            tick(nullptr);
        }
        check(commits==old+2 && g.transactions==0,"bad fence order",cycle);
        gate_tick(&g,v.empty,false);
        for (unsigned i=0;i<10;i++) {
            gate_tick(&g,v.empty,false);
            tick(nullptr);
        }
        check(g.transactions==1 && g.physical==0xf005a004,"MMIO duplicate",cycle);
        gate_reply(&g,false);
        Op zero={16,1,0,62};
        check(tick(&zero),"launch trap",cycle);
        check(gate_start(&g,{0x140,0x142,0xf005a004,WRITE_WORD,false}),"hold after fault",cycle);
        for (unsigned i=0;i<12;i++) {
            unsigned prior=faults;
            bool drained=v.empty;
            tick(nullptr);
            gate_tick(&g,drained,prior!=faults);
        }
        check(g.transactions==1 && g.stage==FREE,"trap leaked store",cycle);
        check(gate_switch(&g,v.empty),"could not switch",cycle);
        tick(nullptr,true,false,true);
        std::vector<Op> p;
        for (unsigned i=0;i<64;i++) p.push_back({0,i,i});
        run(p);
        std::puts("PASS modeled MMIO after DIV drain, older trap cancels store, 64 slots invalid on local reset");
    }

    void randomize()
    {
        const uint32_t edge[]={0,1,2,3,7,0x7fffffff,0x80000000,0x80000001,0xfffffffe,0xffffffff};
        std::vector<Op> p;
        for (auto x:edge) for (auto y:edge) if (y) {
            p.push_back(lit(0,x));
            p.push_back(lit(1,y));
            for (unsigned op=16;op<=19;op++) p.push_back({op,3,0,1});
        }
        for (unsigned i=0;i<8192;i++) {
            p.push_back(lit(0,uint32_t(rng())));
            uint32_t y=rng();
            p.push_back(lit(1,y ? y : 1u));
            for (unsigned op=16;op<=19;op++) p.push_back({op,3,0,1});
        }
        run(p,true);
        p.clear();
        for (unsigned i=0;i<100000;i++) {
            unsigned op=rng()%25, pos=rng()%32;
            unsigned dst=4+rng()%12, a=4+rng()%12, b=4+rng()%12;
            uint32_t imm=(op==12 || op==13) ? pos+32*(rng()%(32-pos)) : rng();
            if (op>=16 && op<=19) b=1;
            p.push_back({op,dst,a,b,imm});
        }
        run(p,true);
        std::printf("PASS differential seed=75 commits=%u traps=%u held clocks=%u edges=%u\n",
                    commits,faults,stalled,cycle);
    }
};

int main()
{
    Driver d;
    d.init();
    d.performance();
    d.overlaps();
    d.disruptions();
    d.randomize();
    guard_tests();
    d.boundaries();
}
