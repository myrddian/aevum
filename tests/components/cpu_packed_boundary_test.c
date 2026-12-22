/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "native_program.h"

enum { OP_NOP = 0x43, OP_CUSTOM = 0x44 };

static void speculative_refusal_can_remain_unconsumed(void)
{
    Program program;
    native_init(&program, false, false);
    handler(&program, OP_NOP, native(word(ALU_PASS_L, L_A, 0, M_ZERO)));
    halt_handler(&program);
    Bench bench;
    bench_init(&bench, &program);
    poke(&bench, 0, OP_NOP); /* NOP in the low slot, HALT in the high slot. */
    assert(run_edges(&bench, 9) == 9);
    assert(bench_observe(&bench, AEVUM_IR_ADDRESS) == 0);

    uint32_t address, data, lanes, waited;
    assert(aevum_cpu_bus_request(bench.cpu, &address, &data, &lanes, &waited) == AEVUM_BUS_READ);
    assert(address == 4 && lanes == 15 && waited == 1);
    uint64_t refusal = (uint64_t)AEVUM_REFUSAL_DIRECTION << AEVUM_BUS_REFUSAL_SHIFT;
    assert(aevum_cpu_tick_bus(bench.cpu, AEVUM_BUS_READY | AEVUM_BUS_REFUSED | refusal) ==
           AEVUM_RETIRED);
    assert(bench_observe(&bench, AEVUM_IR) == OP_HALT);
    assert(bench_observe(&bench, AEVUM_IR_ADDRESS) == 2);
    assert(bench_observe(&bench, AEVUM_NPC) == 4);

    uint64_t saved[AEVUM_CPU_SNAPSHOT_WORDS];
    aevum_cpu_save(bench.cpu, saved);
    assert(saved[18] == 0 && saved[20] == 1); /* The poisoned word is at the new queue head. */
    assert(run_edges(&bench, 1) == 1);
    assert(bench_observe(&bench, AEVUM_PHASE) == AEVUM_HALTED);
    assert(bench_observe(&bench, AEVUM_FAULT) == AEVUM_NO_FAULT);
    assert(bench_observe(&bench, AEVUM_FAULT_COUNT) == 0);
    assert(bench_observe(&bench, AEVUM_FAULT_REPLY) == 0);
    assert(bench_observe(&bench, AEVUM_NATIVE_COUNT) == 2);
    bench_free(&bench);
}

static void effects_survive_failed_admission(uint16_t second, bool illegal)
{
    Program program;
    native_init(&program, false, false);
    handler(&program, OP_NOP, native(to(word(ALU_ADD, L_A, 5, M_ONE), DEST_A, 5)));
    Bench bench;
    bench_init(&bench, &program);
    const uint16_t code[] = {OP_NOP, second};
    poke_slots(&bench, 0, code, sizeof code / sizeof *code);

    assert(run_edges(&bench, 9) == 9);
    assert(bench_a(&bench, 5) == 0);
    assert(run_edges(&bench, 1) == 1);
    assert(bench_a(&bench, 5) == 1);
    assert(bench_observe(&bench, AEVUM_IR) == OP_NOP);
    assert(bench_observe(&bench, AEVUM_NPC) == 2);
    assert(bench_observe(&bench, AEVUM_NATIVE_COUNT) == 1);
    if (illegal) {
        assert(bench_observe(&bench, AEVUM_MICRO_PC) == 5);
        assert(run_edges(&bench, 1) == 1);
        assert(bench_observe(&bench, AEVUM_PHASE) == AEVUM_HALTED);
    } else {
        assert(bench_observe(&bench, AEVUM_PHASE) == AEVUM_FAULTED);
        assert(bench_observe(&bench, AEVUM_FAULT) == AEVUM_DISPATCH_MISSING);
    }
    assert(bench_a(&bench, 5) == 1);
    bench_free(&bench);
}

static void operand_latch_is_one_shot(void)
{
    Program program;
    native_init(&program, false, false);
    handler(&program, OP_LIT, to(word(ALU_PASS_M, L_A, 0, M_NEXT_WORD), DEST_A, 5));
    emit(&program, to(word(ALU_PASS_M, L_A, 0, M_NEXT_WORD), DEST_A, 6));
    Bench bench;
    bench_init(&bench, &program);
    poke(&bench, 0, SHORT_SLOT(OP_LIT, 17));
    assert(run_edges(&bench, 9) == 9);
    assert(bench_observe(&bench, AEVUM_NATIVE_OPERAND_VALID) == 1);
    assert(run_edges(&bench, 1) == 1);
    assert(bench_a(&bench, 5) == 17);
    assert(bench_observe(&bench, AEVUM_NATIVE_OPERAND_VALID) == 0);
    assert(run_edges(&bench, 1) == 1);
    assert(bench_observe(&bench, AEVUM_FAULT) == AEVUM_BAD_INSTRUCTION);
    assert(bench_a(&bench, 6) == 0);
    assert(bench_observe(&bench, AEVUM_NPC) == 2);
    bench_free(&bench);
}

void test_packed_boundaries(void)
{
    speculative_refusal_can_remain_unconsumed();
    effects_survive_failed_admission(0x0105, true);
    effects_survive_failed_admission(OP_CUSTOM, false);
    operand_latch_is_one_shot();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
