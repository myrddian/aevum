/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "cpu_list_video_test.h"
#include "list_compact.h"

#define CHANNEL_A UINT32_C(0xf005e100)
#define CHANNEL_B UINT32_C(0xf005e180)
#define FEATURES UINT32_C(0xf005e018)

static void configure(Bench *bench)
{
    assert(cons32_cpu_configure(bench->cpu, 9) == 1);
    uint32_t bytes = cons32_devices_bytes(CONS32_GRAPHICS_COMPACT, 65536, 16384, 32768, 16777216);
    free(bench->devices);
    bench->devices = calloc(bytes, 1);
    assert(bench->devices != NULL);
    assert(cons32_devices_configure(bench->devices, bytes, CONS32_GRAPHICS_COMPACT, 65536, 16384,
                                    32768, 16777216) == bytes);
    cons32_devices_reset(bench->devices, CONS32_RAM_BYTES);
    cons32_machine_seq_reset(bench->cpu, bench->devices);
}

static void setup(Bench *bench)
{
    video_list_bench(bench);
    configure(bench);
}

/* SYSTEM_FEATURES is shared system I/O. Software may probe it before
 * enabling list support, as well as through a DMA descriptor. */
static void feature_reads(void)
{
    Program program;
    program_init(&program);
    emit(&program, (Microinstruction){.alu = ALU_PASS_L, .mem = MEM_LOAD});
    for (uint32_t enabled = 0; enabled < 2; enabled++) {
        Bench bench;
        bench_init(&bench, &program);
        configure(&bench);
        Cpu *cpu = bench.cpu;
        cpu->list_bus.enabled = enabled;
        cpu->exec.a[0] = FEATURES;
        uint32_t port[8];
        assert(list_bench_step(&bench, port) == CONS32_ADVANCED);
        assert(list_bench_step(&bench, port) == CONS32_ADVANCED);
        list_bench_step(&bench, port);
        assert(port[0] == CONS32_BUS_READ && port[1] == FEATURES && port[5] == 1);
        assert(port[4] == 0 && port[6] == 24 && port[7] == 1);
        bench_free(&bench);
    }
}

static uint32_t peek(Bench *bench, uint32_t address)
{
    uint32_t value;
    assert(cons32_machine_seq_peek(bench->cpu, bench->devices, address, &value));
    return value;
}

static void put(Bench *bench, uint32_t address, uint32_t value)
{
    assert(video_list_cpu_write(bench, address, value) == CONS32_BUS_READY);
}

static void start(Bench *bench, uint32_t bank, const uint32_t *words, uint32_t pairs)
{
    uint32_t base = bank == CHANNEL_A ? 0x1000 : 0x2000;
    for (uint32_t i = 0; i < pairs * 2; i++) {
        le_write(bench->ram + base + 4 * i, words[i]);
    }
    put(bench, bank, base | 3);
    put(bench, bank + 4, pairs | 0x2000);
    put(bench, bank + 0x24, 1);
    assert(peek(bench, bank) == base && peek(bench, bank + 4) == pairs);
    assert(peek(bench, bank + 0x28) == LIST_ACCEPTED);
}

static void advance(Bench *bench)
{
    uint32_t clocks, retired;
    cons32_machine_run(bench->cpu, bench->ram, bench->rom, CONS32_RAM_BYTES,
                       bench->devices, 128, 1, &clocks, &retired);
    assert(clocks == 128);
}

static void registers(void)
{
    Bench bench;
    setup(&bench);
    Cpu *cpu = bench.cpu;
    uint32_t value, words[20];
    cpu->list_bus.enabled = false;
    assert(peek(&bench, FEATURES) == 24);
    assert(!cons32_machine_seq_peek(cpu, bench.devices, CHANNEL_A, &value));
    cpu->list_bus.enabled = true;
    assert(peek(&bench, FEATURES) == 24);
    assert(!cons32_machine_seq_peek(cpu, bench.devices, LIST_CONTROL_BASE, &value));
    assert(!cons32_machine_seq_peek(cpu, bench.devices, CHANNEL_A + 0x2c, &value));
    assert(!cons32_machine_seq_peek(cpu, bench.devices, CHANNEL_B + 0x80, &value));
    assert(cons32_machine_seq_channel(cpu, bench.devices, 1, words));
    assert(!cons32_machine_seq_channel(cpu, bench.devices, 2, words));
    assert(compact_list_access(&cpu->list, bench.devices, CONS32_BUS_READ, CHANNEL_A + 0x10,
                               0, 1) == BUS_FAILURE);
    assert(compact_list_access(&cpu->list, bench.devices, CONS32_BUS_READ, CHANNEL_A,
                               0, 4) == (BUS_REFUSAL(WIDTH) | 0xff0000));
    assert(compact_list_access(&cpu->list, bench.devices, CONS32_BUS_READ, CHANNEL_A + 0x34,
                               0, 15) == (BUS_REFUSAL(DIRECTION) | UINT32_MAX));
    assert(video_list_cpu_write(&bench, CHANNEL_A + 0x24, 1) == BUS_REFUSAL(VALUE));
    assert(video_list_cpu_write(&bench, LIST_STAGE_BASE, 1) == BUS_REFUSAL(LOCKED));
    assert(video_list_cpu_write(&bench, FEATURES, 1) == BUS_REFUSAL(DIRECTION));

    start(&bench, CHANNEL_B, (uint32_t[]){0x70000000, 0}, 1);
    assert(video_list_cpu_write(&bench, CHANNEL_B, 1) == BUS_REFUSAL(BUSY));
    put(&bench, CHANNEL_B + 0x24, 2);
    assert(peek(&bench, CHANNEL_B + 0x28) == LIST_CANCELLED);
    assert(peek(&bench, CHANNEL_B + 0x30) == LIST_EVENT_CANCELLED);
    assert(reg_read(bench.devices, IRQ_PENDING) & (1u << IRQ_SEQUENCER));
    put(&bench, CONS32_IRQ_BASE + 8, 1u << IRQ_SEQUENCER);
    advance(&bench);
    assert(!(reg_read(bench.devices, IRQ_PENDING) & (1u << IRQ_SEQUENCER)));
    assert(peek(&bench, CHANNEL_B + 0x30) == LIST_EVENT_CANCELLED);
    put(&bench, CHANNEL_B + 0x34, LIST_EVENT_CANCELLED);
    assert(peek(&bench, CHANNEL_B + 0x30) == 0);
    bench_free(&bench);
}

static void copy_and_move(void)
{
    Bench bench;
    setup(&bench);
    /* Direction bit swaps the endpoints. High count bits and address low bits are dropped. */
    le_write(bench.ram + 0x3000, 0x5001);
    le_write(bench.ram + 0x3004, 0x4002);
    le_write(bench.ram + 0x3008, 0x80002);
    le_write(bench.ram + 0x300c, 3);
    le_write(bench.ram + 0x4000, 0x11223344);
    le_write(bench.ram + 0x4004, 0x55667788);
    put(&bench, CHANNEL_B + 8, 0x3003);
    put(&bench, CHANNEL_B + 12, 0x201);
    start(&bench, CHANNEL_A, (uint32_t[]){0x1005a004, 2, 0x50000012, 0, 0x60000002, 1,
                                        0x70000000, 0x2005, 0x20000000, 0, 0, 0}, 6);
    start(&bench, CHANNEL_B, (uint32_t[]){0x30000000, 0, 0, 0}, 2);

    /* Both jobs are ready. Grant one RAM beat, hold its owner across the wait,
     * release on READY, then grant the other bank on the next unpresented edge. */
    for (uint32_t i = 0; i < 4; i++) {
        uint32_t port[8];
        list_bench_step(&bench, port);
        assert(port[0] == CONS32_BUS_IDLE);
        list_bench_step(&bench, port);
        assert(port[5] == 2 + i % 2 && port[4] == 0 && !port[7]);
        uint32_t address = port[1];
        list_bench_step(&bench, port);
        assert(port[5] == 2 + i % 2 && port[4] == 1 && port[7] == 1 && port[1] == address);
    }
    Cpu *cpu = bench.cpu;
    cpu->stack.dsp = 0x5000;
    cpu->stack.ds_base = 0x5004;
    cpu->stack.count = 1;
    advance(&bench);
    assert(cpu->stack.entries[stack_slot(&cpu->stack, 0)] == 0x11223344);
    assert(peek(&bench, CHANNEL_A + 0x28) == LIST_DONE);
    assert(peek(&bench, CHANNEL_A + 0x38) == 5);
    assert(peek(&bench, CHANNEL_A + 0x30) == (LIST_EVENT_DONE | 4));
    assert(reg_read(bench.devices, IRQ_ENABLE) == 2);
    assert(peek(&bench, CHANNEL_B + 0x28) == LIST_DONE);
    assert(peek(&bench, CHANNEL_B + 0x3c) == 2);
    assert(le_read(bench.ram + 0x5000) == 0x11223344);
    assert(le_read(bench.ram + 0x5004) == 0x55667788);

    le_write(bench.ram + 0x3000, FEATURES);
    le_write(bench.ram + 0x3004, 0x6000);
    le_write(bench.ram + 0x3008, 1);
    le_write(bench.ram + 0x300c, 0);
    start(&bench, CHANNEL_B, (uint32_t[]){0x30000000, 0, 0, 0}, 2);
    advance(&bench);
    assert(peek(&bench, CHANNEL_B + 0x28) == LIST_DONE);
    assert(le_read(bench.ram + 0x6000) == 24);
    bench_free(&bench);
}

static void fixed_endpoints(void)
{
    Bench bench;
    setup(&bench);
    le_write(bench.ram + 0x3000, 0x5000);
    le_write(bench.ram + 0x3004, 0x4000);
    le_write(bench.ram + 0x3008, 4);
    le_write(bench.ram + 0x300c, 3);
    for (uint32_t bank = CHANNEL_A; bank <= CHANNEL_B; bank += 128) {
        put(&bench, bank + 8, 0x3000);
        put(&bench, bank + 12, 1);
        for (uint32_t mode = 0; mode < 4; mode++) {
            for (uint32_t i = 0; i < 4; i++) {
                le_write(bench.ram + 0x4000 + 4 * i, 10 + i);
                le_write(bench.ram + 0x5000 + 4 * i, 0);
            }
            start(&bench, bank, (uint32_t[]){0x30000000, mode << 8, 0, 0}, 2);
            advance(&bench);
            assert(peek(&bench, bank + 0x28) == LIST_DONE);
            assert(peek(&bench, bank + 0x3c) == 4);
            for (uint32_t i = 0; i < 4; i++) {
                uint32_t expected = mode & 1 ? 10 : 10 + (mode & 2 ? 3 : i);
                assert(le_read(bench.ram + 0x5000 + 4 * i) == ((mode & 2) && i ? 0 : expected));
            }
        }
        start(&bench, bank, (uint32_t[]){0x30000000, 0x101, 0, 0}, 2);
        advance(&bench);
        assert(peek(&bench, bank + 0x28) == (LIST_ERROR | (LIST_INVALID << 8)));
    }
    bench_free(&bench);
}

static void failures(void)
{
    Bench bench;
    setup(&bench);
    const uint32_t invalid = LIST_ERROR | (LIST_INVALID << 8);
    const uint32_t endpoint = LIST_ERROR | (LIST_ENDPOINT << 8);
    start(&bench, CHANNEL_A, (uint32_t[]){0x20000000, 0}, 1);
    start(&bench, CHANNEL_B, (uint32_t[]){0x30000000, 0}, 1);
    advance(&bench);
    assert(peek(&bench, CHANNEL_A + 0x28) == invalid);
    assert(peek(&bench, CHANNEL_B + 0x28) == invalid);
    start(&bench, CHANNEL_A, (uint32_t[]){0x1005e018, 0}, 1);
    start(&bench, CHANNEL_B, (uint32_t[]){0x1005e100, 0}, 1);
    advance(&bench);
    assert(peek(&bench, CHANNEL_A + 0x28) == endpoint);
    assert(peek(&bench, CHANNEL_A + 0x40) == FEATURES);
    assert(peek(&bench, CHANNEL_B + 0x28) == endpoint);
    assert(peek(&bench, CHANNEL_B + 0x40) == CHANNEL_A);
    start(&bench, CHANNEL_A, (uint32_t[]){0x50000002, 0}, 1);
    advance(&bench);
    assert(peek(&bench, CHANNEL_A + 0x28) == invalid);
    assert(peek(&bench, CHANNEL_A + 0x40) == 0);
    assert(peek(&bench, CHANNEL_A + 0x30) == (LIST_EVENT_ERROR | 4));
    bench_free(&bench);
}

/* Idle CPU path, list-enabled CPU path and DMA all see the same bridge.
 * A selected register takes four edges, a memory takes five. */
static void graphics_waits(void)
{
    Bench bench;
    setup(&bench);
    for (uint32_t enabled = 0; enabled < 2; enabled++) {
        ((Cpu *)bench.cpu)->list_bus.enabled = enabled;
        uint32_t addresses[] = {0xf0050000, 0xf0260000, LIST_STAGE_BASE};
        for (uint32_t i = 0; i < 3; i++) {
            video_list_begin_write(&bench, addresses[i], 0x12345678);
            uint32_t port[8];
            list_bench_step(&bench, port);
            uint32_t waits = i == 2 ? 3 : 4;
            for (uint32_t edge = 0; edge <= waits; edge++) {
                list_bench_step(&bench, port);
                assert(port[0] == CONS32_BUS_WRITE && port[1] == addresses[i] && port[5] == 1);
                assert(port[4] == edge && (port[7] & 1) == (edge == waits));
            }
        }
    }
    start(&bench, CHANNEL_A, (uint32_t[]){0x10260000, 0x11223344, 0, 0}, 2);
    uint32_t writes = 0;
    for (uint32_t i = 0; i < 40; i++) {
        uint32_t port[8];
        list_bench_step(&bench, port);
        if (port[0] == CONS32_BUS_WRITE) {
            assert(port[1] == 0xf0260000 && port[2] == 0x11223344 && port[5] == 2);
            assert(port[4] == writes && (port[7] & 1) == (writes == 4));
            writes++;
        }
    }
    assert(writes == 5 && peek(&bench, CHANNEL_A + 0x28) == LIST_DONE);
    start(&bench, CHANNEL_A, (uint32_t[]){0x10abcdef, 0}, 1);
    uint32_t probes = 0;
    for (uint32_t i = 0; i < 20; i++) {
        uint32_t port[8];
        list_bench_step(&bench, port);
        if (port[0] == CONS32_BUS_WRITE) {
            assert(port[1] == 0xf0abcdef && port[4] == probes);
            assert(port[7] == (probes ? 3 : 0));
            probes++;
        }
    }
    assert(probes == 2 && peek(&bench, CHANNEL_A + 0x40) == 0xf0abcdef);
    bench_free(&bench);
}

void test_cpu_list_compact(void)
{
    feature_reads();
    registers();
    copy_and_move();
    fixed_endpoints();
    failures();
    graphics_waits();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
