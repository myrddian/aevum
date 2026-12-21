// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Vcons32_synth.h"
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

static Vcons32_synth dut;
static unsigned clocks;
static const uint32_t command = 0x604, shape = 0x610, image = 0x614, param = 0x618;

static void edge()
{
    dut.clk = 1;
    dut.eval();
    dut.clk = 0;
    dut.eval();
    ++clocks;
}

static void wait_clocks(unsigned n)
{
    while (n--) edge();
}

static uint32_t io(uint32_t addr, bool wr = false, uint32_t val = 0, unsigned refused = 0)
{
    dut.accept = 0;
    dut.writing = wr;
    dut.offset = addr;
    dut.data = val;
    dut.shape_word = val;
    edge();
    dut.accept = 1;
    dut.eval();
    if (dut.refusal != refused) {
        std::fprintf(stderr, "clock %u MMIO %x data %x reason %d expected %u\n",
                     clocks, addr, val, dut.refusal, refused);
        std::abort();
    }
    auto ret = dut.q;
    edge();
    dut.accept = 0;
    wait_clocks(2);
    return ret;
}

static void write_word(unsigned addr, uint32_t val, int refused = 0)
{
    io(addr, true, val, refused);
}

static int sample(uint32_t v)
{
    return int(v ^ 0x200000) - 0x200000;
}

static void tick(int l = 0, int r = 0, int s = 0)
{
    if (clocks < 1448) wait_clocks(1448 - clocks);
    dut.tick = 1;
    dut.eval();
    int a = sample(dut.left), b = sample(dut.right), c = sample(dut.send);
    if (a != l || b != r || c != s) {
        std::fprintf(stderr, "sample (%d %d %d), expected (%d %d %d) at %u\n",
                     a, b, c, l, r, s, clocks);
        std::abort();
    }
    clocks = 0;
    edge();
    dut.tick = 0;
}

static uint32_t op(unsigned id, unsigned d = 0, unsigned x = 0, unsigned y = 0, unsigned k = 0)
{
    return id << 26 | d << 23 | x << 20 | y << 17 | k;
}

static uint32_t lit(unsigned d, int v)
{
    return op(1,d) | (v & 0x7fffff);
}

using Words = std::vector<uint32_t>;

static void start(uint32_t layout, const Words &code, const Words &p = {}, const Words &table = {})
{
    bool ext = layout >> 31;
    unsigned count = ext ? 8960 : 1024;
    unsigned parameter = ext ? 512 : 256;
    write_word(command, 1);
    tick();
    write_word(command, 2);
    write_word(shape, 0x1f28, 3);
    write_word(shape, layout);
    write_word(0x62c, 0x20261215);
    write_word(command, 3, 3);
    for (unsigned i = 0; i < count; i++) {
        uint32_t w = 0;
        if (i < code.size()) w = code[i];
        if (i >= parameter && i < parameter+p.size()) w = p[i-parameter] & 0xffffff;
        if (i >= parameter+256 && i < parameter+256+table.size()) w = table[i-parameter-256];
        write_word(image, w);
        if (clocks >= 1445) tick();
    }
    assert(io(0x61c) == count);
    write_word(image, 0, 3);
    write_word(command, 3);
    tick();
    assert((io(0x608) & 15) == 9);
    write_word(command, 4);
    tick();
    for (unsigned i=0; i<((layout & 0x7f000000) ? 24 : 1); i++) tick();
    assert((io(0x608) & 15) == 12);
}

static void basic()
{
    start(0x1f0f, {
        op(3,1), op(2,2), op(5,1,1,2), op(4,0,1), op(18,3,1),
        op(3,4)|1, op(2,5)|1, op(19,4,4,5,256), op(4,0,4)|1, op(14,3,3,4),
        op(2,5)|2, op(14,6,3,5), op(20,0,6), op(2,5)|3, op(14,6,3,5), op(21,0,6)
    }, {65536,32767,16384,0}, {0,0,16384,0,16384});
    for (int i=0; i<32; i++) write_word(param, (2u<<24) | (i==31 ? 8192 : 0));
    write_word(param, 0, 5);
    write_word(command, 5);
    write_word(param, 0, 4);
    tick(64);
    tick(64);
    assert(io(0x620) == (512u<<16 | 512));
    start(0x1f27, {lit(1,-123), op(20,0,1)});
    tick(-3936);
    assert(io(0x620) == (1280u<<16 | 1280));
    start(0x301, {op(3,1)|64, op(21,0,1)});
    tick();
    assert((io(0x608)&7) == 5 && io(0x624) == 2);
    start(0x300, {op(25)});
    tick();
    assert(io(0x624) == 1);
}

static void wide()
{
    // All four voices look up halfway between the last and first sample of bank 15.
    Words wave(8192);
    wave[8191] = uint32_t(-1001);
    wave[7680] = 1000;
    start(0x8000030c, {
        lit(1,-16384), op(30,2,1,0,15), op(20,0,2),
        lit(3,1<<20), op(4,0,3), op(28), op(29), op(27,4), op(21,0,4),
        op(25,0,3,3), op(26,0,3,3), op(27,5)|1, op(22,0,5)
    }, {4000}, wave);
    // WGET shifts 22, then 23 fractional bits. SEND narrows to the low 16.
    tick(0,2000,0);
    assert(io(0x624) == 0);
    start(0x80000304, {lit(1,-1200000),lit(2,12345),op(25,0,1,2),op(27,3),op(20,0,3)});
    tick(-14128);
}

static void effects()
{
    // Control lane zero publishes a target. Read the previous stereo frame
    // before replacing the delay slot with today's dry sum.
    Words program = {
        op(31,1),op(20,0,1),
        lit(1,321),0,0,0,op(4,0,1),0,0,0,
        op(34,1),op(32,2)|32766,0,0,
        op(33,0,1),op(21,0,2),0,0,
        op(20,0,1),0,0,0
    };
    start(0x83020301, program);
    tick(1284);
    tick(1284,1284);
    assert(io(0x620) == (28u<<16|28));
    write_word(command,6);
    tick();
    write_word(command,4);
    for (int i=0;i<25;i++) tick();
    tick(1284);
    write_word(command,7);
    tick();
    assert((io(0x608)&15)==8);
}

static void boundaries()
{
    // Last four-way issue of every section, including both eight-slot handoffs.
    Words w(424);
    w[232] = lit(1,2345);
    w[236] = op(4,0,1)|1;
    w[0] = op(31,2)|1;
    w[119] = op(20,0,2);
    w[243] = op(34,3);
    w[423] = op(21,0,3);
    start(0xae1e0777,w);
    tick(0,18760);
    assert(io(0x620) == (1264u<<16 | 1264));
    // Force a missed deadline, then cancel an upload. Neither may leak old output.
    wait_clocks(512);
    dut.tick = 1;
    dut.eval();
    assert(dut.left==0 && dut.right==0 && dut.send==0);
    clocks = 0;
    edge();
    dut.tick = 0;
    assert((io(0x608)&7)==5 && io(0x624)==3);
    write_word(command,1);
    tick();
    write_word(command,2);
    write_word(shape,0x300);
    write_word(0x62c,42);
    write_word(image,0);
    write_word(command,6);
    tick();
    assert(io(0x61c)==0 && io(0x60c)==0 && io(0x62c)==0);
    write_word(command,4,4);
    // A control instruction may never write the mix buses.
    w[120] = op(20,0,1);
    start(0xae1e0777,w);
    tick();
    assert(io(0x624)==(120u<<8|2));
    std::puts("PASS 1280 clocks across three sections, missed deadline, QUIET and isolation");
}

extern "C" {
void instrument(uint32_t *, uint32_t *);
void controls(uint32_t *, int32_t);
void reference_mix(const uint32_t *, const uint32_t *, int32_t *, int32_t *);
}

// Two table blends, two cascaded filters, level ramp and stereo gains.
static void chord()
{
    Words p(256), table(512);
    instrument(p.data(),table.data());
    start(0x0f45, {
        0x06008000, 0x06ff7fff, 0x0c800000, 0x09000000, 0x14940000, 0x10100000, 0x1d9a0000,
        0x61380000, 0x49200000, 0x49b00000, 0x08800001, 0x3c160000, 0x08800002, 0x40140000,
        0x0c800001, 0x09000003, 0x14940000, 0x10100001, 0x1d9a0000, 0x61380000, 0x49200000,
        0x49b00000, 0x08800004, 0x40160000, 0x08800005, 0x40140000, 0x47800000, 0x0c800002,
        0x0d000003, 0x09800006, 0x0a000007, 0x3ab40000, 0x149a0000, 0x37100000, 0x10600002,
        0x3ac40000, 0x1bfc0000, 0x1bfa0000, 0x37f00000, 0x3abe0000, 0x152a0000, 0x35200000,
        0x10200003, 0x0c800004, 0x0d000005, 0x09800008, 0x0a000009, 0x3ab40000, 0x149a0000,
        0x34900000, 0x10100004, 0x3ac40000, 0x1b620000, 0x1b6a0000, 0x37600000, 0x3abc0000,
        0x152a0000, 0x35200000, 0x10200005, 0x0d800006, 0x0a00000a, 0x4db80100, 0x10300006,
        0x38960000, 0x0900000b, 0x39140000, 0x50200000, 0x0900000c, 0x39140000, 0x54200000
    }, p, table);
    for (int frame=0; frame<4096; frame++) {
        int32_t l,r;
        reference_mix(p.data(),table.data(),&l,&r);
        Words prev = p;
        controls(p.data(),frame+1);
        int count = 0;
        for (unsigned i=0; i<256; i++) {
            if (p[i] == prev[i]) continue;
            write_word(param, (i<<24) | p[i]);
            ++count;
        }
        if (count) write_word(command,5);
        tick(l,r);
    }
    assert(io(0x620)==(1120u<<16|1120));
    std::puts("PASS 4096 samples, 16 voices and 32 oscillators against the C17 model");
}

int main()
{
    dut.reset = 1;
    wait_clocks(8);
    dut.reset = 0;
    wait_clocks(16);
    write_word(0x01c,0x44535000);
    write_word(0x01c,0xba5e1000);
    assert(io(0x01c)==0x44531000 && io(0x01c)==0 && io(0x600)==0x44535002);
    basic();
    wide();
    effects();
    chord();
    boundaries();
    std::puts("PASS synth MMIO, v1, full budget, faults, wide MAC, table wrap, control and stereo delay");
}
