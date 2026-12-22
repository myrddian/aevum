/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_CPU_LIST_BUS_TEST_H
#define AEVUM_CPU_LIST_BUS_TEST_H

#include "cpu_test.h"

#include "aevum_machine.h"
#include "cpu_state.h"
#include "../../hardware/devices/internal.h"
#include "../../hardware/devices/sound_pcm.h"

#include <stdlib.h>
#include <string.h>

#define VOICE UINT32_C(0xf005b400)
#define LIST_WORD UINT32_C(0x1000)

static inline uint32_t list_bench_step(Bench *bench, uint32_t words[8])
{
    return aevum_machine_step(bench->cpu, bench->ram, bench->rom, AEVUM_RAM_BYTES,
                                bench->devices, words);
}

static inline void list_bench_init(Bench *bench, const Program *program)
{
    bench_init(bench, program);
    Cpu *cpu = bench->cpu;
    cpu->list_bus.enabled = true;
    assert(list_bench_step(bench, NULL) == AEVUM_ADVANCED);
}

static inline void list_loop(Program *program)
{
    program_init(program);
    emit(program, (Microinstruction){.seq = SEQ_JUMP, .cond = COND_ALWAYS});
}

static inline void list_bench_timed(Cpu *cpu, uint32_t channel, uint64_t edge)
{
    cpu->list.channels[channel] = (ListChannel){
        .config = {.list_base = LIST_WORD, .list_count = 3, .authority = LIST_SOUND | 0x100},
        .phase = LIST_PHASE_TIMED_MOVE, .generation = 1, .state = LIST_ARMED,
        .pair = {UINT32_C(0x20000005), (uint32_t)edge},
        .adjacent = {UINT32_C(0x1005b400), 0x123456},
        .flags = LIST_WORD0 | LIST_WORD1 | LIST_ADJACENT0 | LIST_ADJACENT1,
        .wait_mode = 5, .wait_operand = (uint32_t)edge,
    };
    cpu->list.timed_channel = channel + 1;
    cpu->list.timed_generation = 1;
    cpu->list.timed_edge = edge;
    cpu->list.last_timed_edge = edge;
    cpu->list.cooldown_valid = true;
}

static inline void list_bench_start_timed(Bench *bench, uint32_t channel, uint32_t mode,
                                          uint32_t target, uint32_t reg, uint32_t value)
{
    Cpu *cpu = bench->cpu;
    uint32_t base = LIST_WORD + 32 * channel;
    uint32_t address = VOICE + 0x40 * channel + reg;
    cpu->list.channels[channel].config = (ListConfig){
        .list_base = base, .list_count = 3, .authority = LIST_SOUND | (0x100u << channel),
    };
    le_write(bench->ram + base, UINT32_C(0x20000000) | mode);
    le_write(bench->ram + base + 4, target);
    le_write(bench->ram + base + 8, UINT32_C(0x10000000) | (address & 0x0fffffffu));
    le_write(bench->ram + base + 12, value);
    const ListDeviceView view = {.ram_bytes = AEVUM_RAM_BYTES};
    assert(list_control_access(&cpu->list, NULL, &view, AEVUM_BUS_WRITE,
                               LIST_CONTROL_BASE + 0x124 + 0x80 * channel, 1, 15,
                               AEVUM_BUS_PROFILE_V5_1) == AEVUM_BUS_READY);
}

static inline void list_bench_await_timed(Bench *bench, uint32_t channel)
{
    Cpu *cpu = bench->cpu;
    for (uint32_t i = 0; i < 32 && cpu->list.channels[channel].state != LIST_ARMED; i++) {
        list_bench_step(bench, NULL);
    }
    assert(cpu->list.channels[channel].state == LIST_ARMED);
    assert(cpu->list.channels[channel].phase == LIST_PHASE_TIMED_MOVE);
    assert(cpu->list.timed_channel == channel + 1);
}

static inline void list_bench_expect_port(Bench *bench, uint32_t command, uint32_t address, uint32_t source)
{
    uint32_t port[8];
    assert(aevum_machine_bus_request(bench->cpu, port) == command);
    assert(port[0] == command && port[1] == address && port[5] == source);
    assert(port[6] == 0 && port[7] == 0);
}

static inline void list_snapshot_replay(Bench *source, uint32_t budget)
{
    uint64_t words[AEVUM_CPU_SNAPSHOT_WORDS];
    uint64_t resumed[AEVUM_CPU_SNAPSHOT_WORDS];
    Cpu *fork = malloc(sizeof *fork);
    uint8_t *ram = malloc(AEVUM_RAM_BYTES);
    uint8_t *devices = malloc(AEVUM_DEVICE_BYTES);
    assert(fork != NULL && ram != NULL && devices != NULL);
    memcpy(ram, source->ram, AEVUM_RAM_BYTES);
    memcpy(devices, source->devices, AEVUM_DEVICE_BYTES);
    aevum_cpu_save(source->cpu, words);
    assert(aevum_cpu_restore(fork, words));
    assert(aevum_machine_state_valid(fork, devices, AEVUM_RAM_BYTES));
    aevum_cpu_save(fork, resumed);
    assert(memcmp(words, resumed, sizeof words) == 0);

    uint32_t from[8], replay[8];
    for (uint32_t edge = 0; edge < budget; edge++) {
        uint32_t original = list_bench_step(source, from);
        uint32_t restored = aevum_machine_step(fork, ram, source->rom, AEVUM_RAM_BYTES,
                                                devices, replay);
        assert(original == restored && memcmp(from, replay, sizeof from) == 0);
    }
    aevum_cpu_save(source->cpu, words);
    aevum_cpu_save(fork, resumed);
    assert(memcmp(words, resumed, sizeof words) == 0);
    assert(memcmp(source->ram, ram, AEVUM_RAM_BYTES) == 0);
    assert(memcmp(source->devices, devices, AEVUM_DEVICE_BYTES) == 0);
    free(devices);
    free(ram);
    free(fork);
}

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
