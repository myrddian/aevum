/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "pair.h"

#include "cancel.h"
#include "fixture.h"

enum { RUN_EDGES = 4096 };

typedef struct {
    uint32_t maximum, corrected, first_invalid, restored_before, restored_after, reads;
} Cancellation;

static uint32_t restorable(const Cpu *cpu)
{
    uint64_t words[CONS32_CPU_SNAPSHOT_WORDS];
    Cpu other;
    cons32_cpu_save(cpu, words);
    return cons32_cpu_restore(&other, words);
}

/* Start from reset. Writing the native PC on each retirement flushes
 * the preceding speculative fetch before RAM can return READY. */
static void loop(Bench *bench, uint32_t contract)
{
    Program program;
    program_init(&program);
    emit(&program, (Microinstruction){.alu = ALU_PASS_M,
                                      .m = M_FOUR,
                                      .dest_kind = DEST_M_SPACE,
                                      .dest = DEST_NPC,
                                      .seq = SEQ_JUMP,
                                      .cond = COND_ALWAYS});
    pair_machine(bench, &program, contract);
}

static void run(uint32_t contract, uint32_t guard)
{
    Bench b;
    loop(&b, contract);
    Cpu *cpu = b.cpu;
    Cancellation c = {0};
    bool reads[RUN_EDGES];
    bool prior = false;
    for (uint32_t edge = 1; edge <= RUN_EDGES; edge++) {
        bool pending = guard_pending(cpu, guard);
        reads[edge - 1] = cpu->bus.purpose == BUS_PREFETCH && !cpu->bus.waited;
        c.reads += reads[edge - 1];
        if (space_read(cpu, CONS32_RAM_BYTES, guard, &prior) || pending) {
            cpu->list_bus.deny |= BUS_DENY_PREFETCH;
        }
        uint32_t event = list_bench_step(&b, NULL);
        assert(event != CONS32_TRAPPED && event != CONS32_IDLE);
        cpu->list_bus.deny = 0;
        c.corrected += guard_settle(cpu, pending);
        if (cpu->refresh_age > c.maximum) {
            c.maximum = cpu->refresh_age;
        }
        if (edge == REFRESH_DEADLINE - 1) {
            c.restored_before = restorable(cpu);
        }
        if (edge == REFRESH_DEADLINE + 3) {
            c.restored_after = restorable(cpu);
        }
        if (!c.first_invalid && cpu->refresh_age >= REFRESH_DEADLINE + 3) {
            c.first_invalid = edge;
        }
    }
    printf("NPC loop v%u guard=%u edges=%u reads=%u refreshes=%llu corrected=%u max_age=%u "
           "first_overflow=%u restore@111=%u restore@115=%u\n",
           contract, guard, RUN_EDGES, c.reads, (unsigned long long)cpu->refresh_edges, c.corrected,
           c.maximum, c.first_invalid, c.restored_before, c.restored_after);
    if (contract == 9) {
        refresh_windows(reads, RUN_EDGES, guard);
    }
    bench_free(&b);
}

void cancellation_runs(void)
{
    run(8, UNGUARDED);
    run(9, UNGUARDED);
    run(9, DEADLINE_ONLY);
    run(9, SPACE_RAM);
    run(9, SPACE_REPEAT);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
