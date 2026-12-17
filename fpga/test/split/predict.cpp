// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Vcons32_predict.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <random>
#include <string>

struct Instruction {
    uint32_t pc, opcode, length, target;
    bool taken;
};

struct Row {
    uint32_t clock, number, key, operand, next, flags;
};

class Predictor {
    Vcons32_predict rtl;
    std::array<unsigned,256> counts{};
    std::deque<uint32_t> stack;
    unsigned edges = 0;

    uint32_t expected(const Instruction &i) const
    {
        if (i.opcode==14 || i.opcode==16) return i.target;
        if (i.opcode==15 && counts[(i.pc/2)%256]>=2) return i.target;
        if ((i.opcode==17 || i.opcode==81) && !stack.empty()) return stack.back();
        return i.pc+i.length;
    }

    void train(const Instruction &i, bool resolve, bool clear)
    {
        if (clear) stack.clear();
        if (!resolve) return;
        if (i.opcode==15) {
            auto &v=counts[(i.pc/2)%256];
            if (i.taken && v<3) v++;
            if (!i.taken && v>0) v--;
        }
        if (clear) return;
        if (i.opcode==16 || i.opcode==46) {
            if (stack.size()==8) stack.pop_front();
            stack.push_back(i.pc+i.length);
        }
        if ((i.opcode==17 || i.opcode==81) && !stack.empty()) stack.pop_back();
    }

public:
    Predictor()
    {
        rtl.reset=1;
        rtl.clk=0;
        rtl.eval();
        rtl.clk=1;
        rtl.eval();
        rtl.reset=0;
        counts.fill(1);
    }

    void reset()
    {
        rtl.reset=1;
        rtl.clk=0;
        rtl.eval();
        rtl.clk=1;
        rtl.eval();
        rtl.reset=0;
        counts.fill(1);
        stack.clear();
    }

    uint32_t step(Instruction lookup, Instruction older, bool resolve=true, bool clear=false)
    {
        rtl.clk=0;
        rtl.pc=lookup.pc;
        rtl.opcode=lookup.opcode;
        rtl.wide=lookup.length==6;
        rtl.target=lookup.target;
        rtl.resolve=resolve;
        rtl.resolved_pc=older.pc;
        rtl.resolved_opcode=older.opcode;
        rtl.resolved_wide=older.length==6;
        rtl.taken=older.taken;
        rtl.clear_stack=clear;
        rtl.eval();
        uint32_t result=rtl.next_pc;
        if (result!=expected(lookup)) {
            std::fprintf(stderr,"predictor edge %u pc=%08x expected=%08x got=%08x\n",
                         edges,lookup.pc,expected(lookup),result);
            std::abort();
        }
        rtl.clk=1;
        rtl.eval();
        train(older,resolve,clear);
        edges++;
        return result;
    }
};

static void synthetic()
{
    Predictor p;
    std::mt19937 rng{75};
    unsigned ops[]={0,14,15,15,15,16,17,46,47,81};
    auto random=[&](){
        return Instruction{uint32_t(rng()&~1u),ops[rng()%10],rng()%2?6u:2u,uint32_t(rng()),bool(rng()%2)};
    };
    Instruction call={0xfffffffcu,16,6,0x12345678,true};
    Instruction ret={0xf0000000u,17,2,0,true};
    for (int i=0;i<18;i++) {
        p.step(ret,call);
        call.pc+=0x1000002;
    }
    for (int i=0;i<10;i++) p.step(ret,ret);
    Instruction jz={0x102u,15,2,0x80,true};
    p.step(jz,jz);
    p.step(jz,jz);
    p.step(jz,call);
    p.reset();
    p.step(jz,ret,false);
    p.step(ret,jz,false);
    for (unsigned i=0;i<100000;i++) {
        auto a=random();
        auto b=random();
        if (i%2) a.pc=b.pc^0x200;
        bool train=(rng()%4)!=0;
        bool clear=(rng()%127)==0;
        p.step(a,b,train,clear);
    }
    std::puts("PASS predictor 100000 simultaneous lookups and resolutions, aliases, wrap, overflow and clear");
}

// Optional six-word, little-endian monitor records. Each trace row is
// predicted before its own resolution, with no speculative state updates.
static void replay(const char *directory, const char *name, unsigned begin, unsigned end)
{
    Predictor p;
    auto file=std::string(directory)+"/"+name+".bin";
    FILE *stream=std::fopen(file.c_str(),"rb");
    if (!stream) std::abort();
    unsigned jz=0, right=0, returns=0, correct=0;
    Row row;
    while (std::fread(&row,sizeof row,1,stream)==1) {
        if (row.clock<begin*1000000) continue;
        if (row.clock>=end*1000000) break;
        Instruction i={row.key&0xffffff,row.key>>24,row.flags&255,row.operand,bool(row.flags>>8)};
        auto guess=p.step(i,i);
        if (i.opcode==15) {
            jz++;
            right+=guess==(i.taken ? i.target : i.pc+i.length);
        } else if (i.opcode==17 || i.opcode==81) {
            returns++;
            correct+=guess==row.next;
        }
    }
    std::fclose(stream);
    if (!jz || !returns) std::abort();
    std::printf("PASS %s JZ %u/%u %.2f%% RET %u/%u %.2f%%\n",name,right,jz,100.*right/jz,
                correct,returns,100.*correct/returns);
}

int main(int argc,char **argv)
{
    synthetic();
    if (argc==2) {
        replay(argv[1],"window",85,125);
        replay(argv[1],"AFTERGLOW",60,85);
        replay(argv[1],"COPBLIT2",60,85);
        replay(argv[1],"RAILBALL",60,85);
    }
}
