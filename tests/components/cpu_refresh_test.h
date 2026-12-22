/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_CPU_REFRESH_TEST_H
#define AEVUM_CPU_REFRESH_TEST_H

#include "native_program.h"

#include "aevum_machine.h"
#include "cpu_state.h"
#include "refresh.h"

/* Helpers for the bus memory v9 refresh tests (cpu_refresh_test.c, cpu_refresh_mixed_test.c). */

static inline Cpu *refresh_cpu(const Bench *bench)
{
    return bench->cpu;
}

static inline uint32_t refresh_age(const Bench *bench)
{
    return refresh_cpu(bench)->refresh_age;
}

/*
 * One edge. machine selects aevum_machine_step (the machine loop's CPU edge); otherwise the
 * host loop of aevum_cpu_tick_bus over RAM and ROM. Returns the reply of the transaction
 * presented on the edge, or zero when none was.
 */
static inline uint64_t refresh_edge(Bench *bench, bool machine)
{
    if (machine) {
        uint32_t words[8];
        assert(aevum_machine_step(bench->cpu, bench->ram, bench->rom, AEVUM_RAM_BYTES,
                                   bench->devices, words) != AEVUM_TRAPPED);
        return words[0] == AEVUM_BUS_IDLE ? 0 : (uint64_t)words[7] << 32 | words[6];
    }
    uint32_t address, data, lanes, waited;
    uint32_t command = aevum_cpu_bus_request(bench->cpu, &address, &data, &lanes, &waited);
    uint64_t reply = command == AEVUM_BUS_IDLE ? 0 :
                     aevum_memory_cycle(bench->ram, bench->rom, AEVUM_RAM_BYTES, command,
                                         address, data, lanes, waited);
    assert(aevum_cpu_tick_bus(bench->cpu, reply) != AEVUM_TRAPPED);
    return reply;
}

/* Makes M15 all ones, sets A0 to address and loops on LOAD [A0] -> A1. Returns the loop word. */
static inline uint32_t refresh_load_loop(Program *program, uint32_t address)
{
    program_init(program);
    emit(program, to(word(ALU_NOT, L_A, 255, M_ZERO), DEST_M_SPACE, 15));
    emit_constant(program, 0, address);
    Microinstruction load = to(word(ALU_PASS_L, L_A, 0, M_ZERO), DEST_A, 1);
    load.mem = MEM_LOAD;
    load.seq = SEQ_JUMP;
    load.cond = COND_ALWAYS;
    load.target = program->next;
    return emit(program, load);
}

#define REFRESH_OP_LOAD 0x0c
#define REFRESH_DATA_WORD UINT32_C(0x40)

/* A native interpreter with LIT, ADD, JMP, a LOAD of TOS and HALT. */
static inline void refresh_native_mix(Program *program)
{
    native_init(program, false, false);
    lit_handler(program);
    add_handler(program);
    jmp_handler(program);
    Microinstruction load = to(word(ALU_PASS_L, L_TOS, 0, M_ZERO), DEST_M_SPACE, DEST_TOS);
    load.mem = MEM_LOAD;
    handler(program, REFRESH_OP_LOAD, native(load));
    halt_handler(program);
}

/* A native loop whose prefetch stream shares the bus with one RAM load per pass. */
static inline void refresh_native_code(Bench *bench)
{
    const uint16_t code[] = {SHORT_SLOT(OP_LIT, 0), SHORT_SLOT(OP_LIT, REFRESH_DATA_WORD),
                             REFRESH_OP_LOAD, OP_ADD, LONG_SLOTS(OP_JMP, 2)};
    poke_slots(bench, 0, code, sizeof code / sizeof *code);
    poke(bench, REFRESH_DATA_WORD, 3);
}

static inline void refresh_bench(Bench *bench, const Program *program, uint32_t contract)
{
    bench_init(bench, program);
    assert(aevum_cpu_configure(bench->cpu, contract) == 1);
}

static inline void park_program(Program *program)
{
    program_init(program);
    program->control[0] = MICRO_WAIT_IRQ_WORD;
}

/* A CPU that parks in Interrupt_Wait on its first edges: every edge after is bus-free. */
static inline void park_bench(Bench *bench, uint32_t contract)
{
    Program program;
    park_program(&program);
    refresh_bench(bench, &program, contract);
    refresh_cpu(bench)->exec.ie = 1;
    refresh_cpu(bench)->fetch.native_mode = 1;
}

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
