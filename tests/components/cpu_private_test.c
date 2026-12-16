// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "stack_program.h"
#include "snapshot.h"
#include "stack.h"

static void start_private(Bench *bench, Program *program)
{
    Program empty;
    program_init(&empty);
    bench_init(bench, &empty);
    assert(cons32_cpu_load_private_program(bench->cpu, program->control, program->dispatch));
    cons32_cpu_reset(bench->cpu);
}

static void full_file(Program *program)
{
    prelude(program, 20, 2);
    emit(program, push_m(M_ONE));
    for (unsigned i = 1; i < 64; i++) {
        emit(program, push_m(M_FOUR));
    }
    emit(program, to(word(ALU_PASS_M, L_A, 20, M_CTX), DEST_A, 7));
}

static void full_depth(void)
{
    Program p;
    full_file(&p);
    emit(&p, to(word(ALU_PASS_L, L_DEEP, 63, M_ZERO), DEST_M_SPACE, DEST_XCHG));
    emit(&p, to(word(ALU_PASS_L, L_DEEP, 63, M_ZERO), DEST_A, 6));
    emit(&p, with_stack(to(word(ALU_PASS_L, L_DEEP, 63, M_ZERO), DEST_M_SPACE, DEST_TOS), STACK_PUSH));
    Bench b;
    start_private(&b, &p);
    assert(!cons32_cpu_load_program(b.cpu, p.control, p.dispatch));
    run_edges(&b, 150);
    assert(bench_observe(&b, CONS32_PHASE) == CONS32_HALTED);
    assert(bench_observe(&b, CONS32_MICRO_PC) == 2);
    assert(bench_a(&b, 7) == 64 && bench_a(&b, 6) == 4);
    assert(bench_observe(&b, CONS32_BUFFERED) == 64);
    assert(bench_observe(&b, CONS32_TOS) == 1);
    assert(bench_observe(&b, CONS32_DSP) == STACK_BASE);
    assert(b.logged == 0);
    uint64_t words[CONS32_CPU_SNAPSHOT_WORDS];
    cons32_cpu_save(b.cpu, words);
    assert(words[6018] == 4 && words[SW_STACK] == 1 && words[SW_STACK + 63] == 4);
    cons32_cpu_init(b.cpu);
    assert(cons32_cpu_restore(b.cpu, words));
    assert(bench_observe(&b, CONS32_BUFFERED) == 64);
    assert(bench_observe(&b, CONS32_TOS) == 1);
    words[SW_WRITE_BACK] = WRITE_BACK_DONE;
    assert(!cons32_cpu_restore(b.cpu, words));
    words[SW_WRITE_BACK] = 0;
    words[SW_BUFFERED] = 65;
    assert(!cons32_cpu_restore(b.cpu, words));
    words[SW_BUFFERED] = 64;
    words[6018] = 0;
    assert(!cons32_cpu_restore(b.cpu, words));
    bench_free(&b);
}

static void no_alias(void)
{
    Program p;
    full_file(&p);
    emit(&p, with_stack(to(word(ALU_PASS_L, L_TOS, 63, M_ZERO), DEST_M_SPACE, DEST_DEEP), STACK_POP));
    emit(&p, to(word(ALU_PASS_M, L_A, 0, M_ZERO), DEST_M_SPACE, DEST_DSP));
    emit(&p, to(word(ALU_PASS_M, L_A, 0, M_FOUR), DEST_M_SPACE, DEST_DS_BASE));
    emit(&p, (Microinstruction){.m = M_ONE, .mem = MEM_STORE});
    emit(&p, to((Microinstruction){.mem = MEM_LOAD}, DEST_A, 5));
    emit(&p, with_stack(to(word(ALU_PASS_L, L_DEEP, 62, M_ZERO), DEST_M_SPACE, DEST_TOS), STACK_PUSH));
    Bench b;
    start_private(&b, &p);
    run_edges(&b, 150);
    assert(bench_observe(&b, CONS32_PHASE) == CONS32_HALTED);
    assert(bench_observe(&b, CONS32_BUFFERED) == 64 && bench_observe(&b, CONS32_DSP) == 0);
    assert(bench_a(&b, 5) == 1);
    BusEvent events[3];
    assert(bench_ready(&b, CONS32_BUS_WRITE, events, 3) == 1);
    assert(bench_ready(&b, CONS32_BUS_READ, events, 3) == 1);
    stack_snoop_write(b.cpu, 0, UINT32_MAX, 15);
    for (unsigned i = 0; i < 64; i++) {
        uint32_t value;
        assert(cons32_cpu_stack_buffer(b.cpu, i, &value) && value == 4);
    }
    bench_free(&b);
}

static void invalid_index(void)
{
    Program p;
    full_file(&p);
    Microinstruction go = to(word(ALU_PASS_M, L_A, 0, M_ZERO), DEST_M_SPACE, DEST_NPC);
    go.seq = SEQ_NATIVE;
    emit(&p, go);
    p.dispatch[0x2d] = emit(&p, with_stack(
        to(word(ALU_PASS_L, L_DEEP, STACK_DEEP_OPERAND, M_ZERO), DEST_M_SPACE, DEST_TOS), STACK_PUSH));
    Bench b;
    start_private(&b, &p);
    b.ram[0] = 0xfe;
    b.ram[1] = 0x2d;
    for (unsigned i = 2; i < 6; i++) {
        b.ram[i] = 0xff;
    }
    run_edges(&b, 150);
    assert(bench_observe(&b, CONS32_PHASE) == CONS32_HALTED);
    assert(bench_observe(&b, CONS32_MICRO_PC) == 1);
    assert(bench_observe(&b, CONS32_BUFFERED) == 64);
    bench_free(&b);
}

static void failed_store(void)
{
    Program p;
    program_init(&p);
    emit(&p, push_m(M_ONE));
    emit(&p, (Microinstruction){.m = M_TOS, .stack = STACK_POP, .mem = MEM_STORE});
    Bench b;
    start_private(&b, &p);
    run_edges(&b, 3);
    assert(bench_observe(&b, CONS32_PHASE) == CONS32_BUS_WAIT);
    cons32_cpu_tick_bus(b.cpu, 0);
    assert(bench_observe(&b, CONS32_TOS) == 1);
    cons32_cpu_tick_bus(b.cpu, CONS32_BUS_ERROR | CONS32_BUS_READY);
    assert(bench_observe(&b, CONS32_PHASE) == CONS32_FAULTED);
    assert(bench_observe(&b, CONS32_BUFFERED) == 1 && bench_observe(&b, CONS32_TOS) == 1);
    bench_free(&b);
}

void test_private_operands(void)
{
    full_depth();
    no_alias();
    invalid_index();
    failed_store();
}
