// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "protection.h"

static void full_address_tests()
{
    gate g{};
    g.ram_frames=4096;
    page_leaf low{}, above_ram{}, device_va{}, last{};
    g.directory[0]=&low;
    g.directory[0x0105a004u>>22]=&above_ram;
    g.directory[0xf005a004u>>22]=&device_va;
    g.directory[1023]=&last;
    constexpr unsigned rw=VALID|USER_PAGE|WRITABLE;
    low.entry[0x5a]=(1u<<12)|rw;
    above_ram.entry[0x5a]=(2u<<12)|rw;
    device_va.entry[0x5a]=(3u<<12)|VALID|USER_PAGE;
    last.entry[1023]=(4095u<<12)|VALID|USER_PAGE|EXECUTABLE;
    auto access=[&](uint32_t va, access_kind kind, bool user, reason fault, uint32_t pa) {
        unsigned before=g.transactions;
        check(gate_start(&g,{0x1000,0x1002,va,kind,user}),"busy",va);
        gate_tick(&g,true,false);
        check(g.fault==fault && g.request.address==va,"wrong virtual address or fault",va);
        if (fault==OK) {
            check(g.stage==ISSUED && g.physical==pa && g.transactions==before+1,"wrong target",va);
            gate_reply(&g,false);
        } else {
            check(g.stage==TRAPPED && g.transactions==before,"rejected request escaped",va);
            g.stage=FREE;
        }
    };
    // Same low 24 bits. Only a privileged identity access selects IRQ ENABLE.
    access(0x0005a004,WRITE_WORD,true,OK,0x1004);
    access(0x0105a004,WRITE_WORD,true,OK,0x2004);
    access(0xf005a004,READ_WORD,true,OK,0x3004);
    access(0xf005a004,WRITE_WORD,true,PERMISSION,0);
    access(0xf005a004,WRITE_WORD,false,OK,0xf005a004);
    access(0xffffffff,READ_BYTE,true,OK,0x00ffffff);
    access(0xfffffffc,EXECUTE,true,OK,0x00fffffc);
    access(0xffffeffc,READ_WORD,true,MISSING,0);
    // Compare two installed RAM profiles with exactly the same virtual page.
    above_ram.entry[0x5a]=0x01fff000u|rw;
    access(0x0105affc,WRITE_WORD,true,FRAME_RANGE,0);
    g.ram_frames=8192;
    access(0x0105affc,WRITE_WORD,true,OK,0x01fffffc);
    above_ram.entry[0x5a]=0x02000000u|rw;
    access(0x0105a004,READ_WORD,true,FRAME_RANGE,0);
    above_ram.entry[0x5a]=0xf005a000u|rw;
    access(0x0105a004,WRITE_WORD,true,FRAME_RANGE,0);
    access(0x0005a004,READ_WORD,true,OK,0x1004);
    check(gate_switch(&g,true),"switch high mapping",0);
    check(g.ram_frames==8192,"root change altered physical capacity",0);
    std::puts("PASS 16/32 MiB frame bounds, no truncation or user mapping of physical MMIO");
    access(0xfffffffc,READ_WORD,true,MISSING,0);
    std::puts("PASS 4 GiB virtual addresses, independent high mappings, physical MMIO and top page");
}

static void guard_tests()
{
    full_address_tests();
    gate g{};
    g.ram_frames=4096;
    page_leaf low{}, replacement{};
    g.directory[0]=&low;
    auto put=[&](unsigned page, unsigned frame, unsigned flags) {
        low.entry[page]=(frame<<12)|flags;
    };
    auto begin=[&](uint32_t va, access_kind type, bool user=true) {
        check(gate_start(&g,{0x1ffe,0x2004,va,type,user}),"gate busy",0);
        gate_tick(&g,true,false);
    };
    auto deny=[&](uint32_t va, access_kind type, reason why) {
        unsigned before=g.transactions;
        begin(va,type);
        check(g.transactions==before && g.fault==why,"denial escaped",va);
        if (type==EXECUTE) gate_consume(&g);
        check(g.stage==TRAPPED && g.request.address==va && g.request.user,"fault metadata",va);
        g.stage=FREE;
    };
    put(0,0,VALID|USER_PAGE|WRITABLE);
    put(1,33,VALID|USER_PAGE|EXECUTABLE);
    put(2,55,VALID|USER_PAGE|WRITABLE);
    put(3,66,VALID|USER_PAGE|WRITABLE|EXECUTABLE);
    put(4,77,VALID);
    put(0x5a,1,VALID|USER_PAGE|WRITABLE);
    deny(0,READ_WORD,MISSING);
    deny(0x7000,WRITE_WORD,MISSING);
    deny(0x1000,WRITE_WORD,PERMISSION);
    deny(0x2000,EXECUTE,PERMISSION);
    deny(0x3000,READ_WORD,PERMISSION);
    deny(0x4000,READ_WORD,PERMISSION);
    deny(0x0105a004,WRITE_WORD,MISSING);
    deny(0xf005a004,READ_WORD,MISSING);
    deny(0xfffe0000,EXECUTE,MISSING);
    begin(0x0005a004,WRITE_WORD);
    check(g.stage==ISSUED && g.physical==0x1004,"physical mapping",0);
    gate_redirect(&g);
    check(!g.discarded && !gate_switch(&g,true),"store canceled",0);
    gate_reply(&g,false);
    begin(0xf005a004,READ_WORD,false);
    check(g.stage==ISSUED && g.physical==0xf005a004,"kernel alias",0);
    gate_reply(&g,false);
    begin(0xf005a004,EXECUTE,false);
    check(g.stage==POISONED && g.fault==PERMISSION,"kernel speculated device",0);
    gate_redirect(&g);
    begin(0x1ffe,EXECUTE);
    check(g.physical==0x21ffe,"instruction mapping",0);
    gate_reply(&g,false);
    begin(0x2000,EXECUTE);
    check(g.stage==POISONED && g.request.pc==0x1ffe,"cross-page poison",0);
    gate_redirect(&g);
    begin(0x2000,EXECUTE);
    gate_consume(&g);
    check(g.stage==TRAPPED && g.request.pc==0x1ffe && g.request.next==0x2004,"fault pc",0);
    g.stage=FREE;
    begin(0x1000,EXECUTE);
    gate_redirect(&g);
    check(!gate_switch(&g,true),"stale fetch active",0);
    gate_reply(&g,true);
    check(g.stage==FREE && g.fault==OK && gate_switch(&g,true),"stale reply poisoned",0);
    deny(0x2000,READ_WORD,MISSING);
    g.directory[0]=&replacement;
    replacement.entry[1]=(78u<<12)|VALID|USER_PAGE|EXECUTABLE;
    begin(0x1000,READ_WORD);
    check(g.physical==0x4e000,"same VA remap",0);
    gate_reply(&g,true);
    check(g.fault==BUS && g.request.address==0x1000,"lost virtual address",0);
    std::puts("PASS C model user/kernel permissions, high aliases, execute poison, stale fetch, remap, bus fault");
}
