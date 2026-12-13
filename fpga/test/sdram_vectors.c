// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include "cons32.h"
#include <inttypes.h>
#include <stdio.h>

#ifndef RAM_BITS
#define RAM_BITS 15
#endif
enum { RAM_BYTES = 1u << RAM_BITS, SWEEP_BYTES = 32768 };
static uint8_t ram[RAM_BYTES];

static void transfer(unsigned command, unsigned address, uint32_t data, unsigned lanes)
{
    for (unsigned edge = 0; edge < 2; ++edge) {
        uint64_t reply = cons32_memory_cycle(ram, NULL, RAM_BYTES, command, address, data, lanes, edge);
        printf("%x %08x %08" PRIx32 " %x %09" PRIx64 "\n", command, address, data, lanes, reply);
        if (command == CONS32_BUS_IDLE || (reply & CONS32_BUS_READY)) {
            break;
        }
    }
}

int main(void)
{
    uint32_t noise = 7;
    for (unsigned addr = 0; addr < SWEEP_BYTES; addr += 4) {
        transfer(CONS32_BUS_READ, addr, 0, 15);
    }
    for (unsigned i = 0; i < 2048; ++i) {
        noise = noise * 1664525u + 1013904223u;
        unsigned addr = noise & (RAM_BYTES - 4);
        unsigned lanes = 1 + i % 15;
        transfer(CONS32_BUS_WRITE, addr, noise, lanes);
        transfer(CONS32_BUS_READ, addr, 0, lanes);
    }
    for (unsigned addr = 0; addr < SWEEP_BYTES; addr += 4) {
        transfer(CONS32_BUS_READ, addr, 0, 15);
    }
    // Exercise all eight three-transfer direction patterns on the same chip/bank,
    // including uninterrupted writes, with refresh landing at different points.
    for (unsigned pattern = 0; pattern < 8; ++pattern) {
        for (unsigned i = 0; i < 768; ++i) {
            unsigned direction = (pattern >> (i % 3)) & 1;
            unsigned addr = (i & 1 ? 0x4000u : 0u) + (i % 5) * 4u;
            transfer(direction ? CONS32_BUS_WRITE : CONS32_BUS_READ, addr, ++noise, 1 + i % 15);
        }
    }
    // Distinct patterns on every address bit detect aliases that immediate readback misses.
    for (unsigned bit = 2; bit < RAM_BITS; ++bit) {
        transfer(CONS32_BUS_WRITE, 1u << bit, 0xab000000u + bit, 15);
    }
    transfer(CONS32_BUS_WRITE, RAM_BYTES - 4, 0x1234abcdu, 15);
    for (unsigned bit = 2; bit < RAM_BITS; ++bit) {
        transfer(CONS32_BUS_READ, 1u << bit, 0, 15);
    }
    transfer(CONS32_BUS_READ, RAM_BYTES - 4, 0, 15);
    transfer(CONS32_BUS_WRITE, RAM_BYTES, 1, 15);
    transfer(CONS32_BUS_READ, 1, 0, 15);
    transfer(CONS32_BUS_WRITE, 0, 1, 0);
    transfer(3, 0, 0, 15);
    transfer(CONS32_BUS_IDLE, 0, 0, 0);
    return 0;
}
