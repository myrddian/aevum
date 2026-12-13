// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include "stack_program.h"

static Microinstruction pick(uint32_t depth)
{
    return with_stack(to(word(ALU_PASS_L, L_DEEP, depth, M_ZERO), DEST_M_SPACE, DEST_TOS), STACK_PUSH);
}

static Microinstruction exchange(uint32_t depth)
{
    return to(word(ALU_PASS_L, L_DEEP, depth, M_FOUR), DEST_M_SPACE, DEST_XCHG);
}

// STOREB changes byte lane 1 of NOS while XCHG writes TOS and the indexed slot.
// Check both a shared write address and two distinct addresses.
static void check_store_exchange(uint32_t depth)
{
    Program program;
    prelude(&program, 20, 2);
    emit_constant(&program, 1, STACK_BASE - 8u + 1u);
    emit_constant(&program, 2, 0x11223344);
    emit_constant(&program, 3, 0x55667788);
    emit(&program, push_a(depth == 2 ? 1 : 2));
    emit(&program, push_a(depth == 2 ? 2 : 1));
    emit(&program, push_a(3));
    Microinstruction store = exchange(depth);
    store.mem = MEM_STOREB;
    emit(&program, store);
    if (depth == 1) {
        // A read-only cycle drains the coherent word before PICK reads it again.
        emit(&program, to(word(ALU_PASS_L, L_DEEP, 1, M_ZERO), DEST_A, 4));
    }
    emit(&program, pick(1));
    emit(&program, push_m(M_ONE));
    emit(&program, exchange(3));
    emit(&program, pick(3));

    Bench bench;
    bench_init(&bench, &program);
    run_edges(&bench, 200);
    assert(bench_observe(&bench, CONS32_PHASE) == CONS32_HALTED);
    uint32_t merged = depth == 1 ? 0x55660488u : 0x11220444u;
    assert(bench_observe(&bench, CONS32_NOS) == merged);
    assert(bench_observe(&bench, CONS32_TOS) == 1);
    if (depth == 1) assert(bench_a(&bench, 4) == merged);
    bench_free(&bench);
}

void test_stack_ports(void)
{
    check_store_exchange(1);
    check_store_exchange(2);
}
