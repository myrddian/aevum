// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Vcons32_operand_file.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

// Linear, oldest-first specification. No ring slots or RAM addresses.
class Fixture {
    Vcons32_operand_file rtl;
    std::vector<uint32_t> words;
    unsigned edge = 0;
    uint32_t slot(unsigned d) const {
        return d < words.size() ? words[words.size() - 1 - d] : 0;
    }
    void compare(const char *name, uint32_t observed, uint32_t expected) {
        if (observed == expected) return;
        std::fprintf(stderr,"seed 68 edge %u %s RTL %08x expected %08x operation %u dest %u index %u\n",
                     edge, name, observed, expected, rtl.operation, rtl.destination, rtl.depth);
        std::exit(1);
    }
    void check() {
        compare("count",rtl.live,words.size());
        compare("tos",rtl.tos,slot(0));
        compare("nos",rtl.nos,slot(1));
    }
public:
    void step(unsigned move, unsigned dest, uint32_t data, uint32_t index = 0,
              bool pick = false, bool hold = false, bool reset = false, unsigned reads = 0) {
        ++edge;
        rtl.clk = 0;
        rtl.reset = reset;
        rtl.operation = move;
        rtl.retire = !hold;
        rtl.destination = dest;
        rtl.depth = index;
        rtl.indexed = pick || dest == 3 || dest == 4;
        rtl.read_need = reads;
        rtl.value = pick || dest == 4 ? slot(index) : data;
        rtl.eval();
        const int count = words.size();
        const int pops = move == 2 ? 1 : move == 3 ? 2 : 0;
        const int next = count + (move == 1) - pops;
        const bool empty = reads > words.size() || pops > count ||
            (rtl.indexed && index >= words.size()) || (dest <= 2 && next < int(dest));
        const int fault = empty ? 1 : next > 64 ? 2 : 0;
        if (!reset) {
            check();
            compare("fault",rtl.fault,fault);
            if (!fault && rtl.indexed) compare("deep",rtl.deep_value,slot(index));
        }
        if (reset) words.clear();
        else if (!hold && !fault) {
            if (dest == 4) std::swap(words.back(), words[count-1-index]);
            if (dest == 3) words[count-1-index] = rtl.value;
            words.resize(next, 0);
            if (dest == 1 || dest == 2) words[next-dest] = rtl.value;
        }
        rtl.clk = 1;
        rtl.eval();
        check();
    }
    unsigned count() const { return words.size(); }
};

int main() {
    Fixture t;
    t.step(0,0,0,0,false,false,true);
    for (unsigned i=0; i<64; ++i) t.step(1,1,i+1);
    t.step(1,1,0,63,true);
    t.step(0,4,0,63);
    t.step(2,3,55,63);
    t.step(0,4,0,0xffffffff);
    t.step(1,1,0,62,true);
    for (unsigned i=0; i<64; ++i) t.step(2,0,0);
    std::mt19937 r(68);
    for (unsigned i=0; i<100000; ++i) {
        const unsigned d = r()%8 == 0 ? r() : r()%(t.count()+1);
        const unsigned k = r()%12;
        const bool hold = (r()%8)==0;
        const bool reset = (i%7001)==0;
        if (k<3) t.step(1,1,r(),0,false,hold,reset);
        else if (k==3) t.step(1,1,0,d,true,hold,reset);
        else if (k==4) t.step(0,4,0,d,false,hold,reset);
        else if (k==5) t.step(2,3,r(),d,false,hold,reset);
        else if (k==6) t.step(0,3,r(),d,false,hold,reset);
        else if (k==7) t.step(3,r()%3,r(),0,false,hold,reset);
        else if (k==8) t.step(2,r()%3,r(),0,false,hold,reset);
        else if (k==9) t.step(1,2,r(),0,false,hold,reset);
        else t.step(0,r()%3,r(),0,false,hold,reset,r()%3);
    }
    std::puts("PASS private operand file, 100000 randomized edges with seed 68");
}
