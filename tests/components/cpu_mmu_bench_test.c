// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "stack_program.h"
#include "mmu.h"
#include "snapshot.h"

/*
 * A microprogram sets ROOT and CTRL and ENTERs user code at USER_PC. Opcode 7 loads DATA_VA into
 * A5, opcode 8 loads an absent page and opcode 9 stores to the read-only data page. Every handler
 * and vector 7 end in HALT. The page tables: ROOT 0x4000, one leaf table at 0x5000 mapping VA page
 * 1 to code at 0x8000 and VA page 2 to read-only data at 0x9000. Each edge's state must restore.
 */

#define ROOT UINT32_C(0x4000)
#define LEAF UINT32_C(0x5000)
#define USER_PC UINT32_C(0x1000)
#define DATA_VA UINT32_C(0x2040)
#define ABSENT_VA UINT32_C(0x3000)
#define DATA_VALUE UINT32_C(0x12345678)
#define EXIT_VECTOR 7u

static void put_word(uint8_t *ram, uint32_t address, uint32_t value)
{
    for (uint32_t i = 0; i < 4; i++) {
        ram[address + i] = (uint8_t)(value >> (8 * i));
    }
}

static Microinstruction ctx_write(uint32_t selector, uint32_t m)
{
    return to(word(ALU_PASS_M, L_A, selector, m), DEST_M_SPACE, DEST_CTX);
}

static Microinstruction set_m0(uint32_t a)
{
    return to(word(ALU_PASS_L, L_A, a, M_ZERO), DEST_M_SPACE, 0);
}

static void build(Program *p, uint32_t ctrl, uint32_t user_pc)
{
    prelude(p, 20, 2);
    emit_constant(p, 1, ROOT);
    emit_constant(p, 2, user_pc);
    emit_constant(p, 3, DATA_VA);
    emit_constant(p, 4, ABSENT_VA);
    emit(p, set_m0(1));
    emit(p, ctx_write(MMU_CTX_ROOT, 0));
    emit(p, ctx_write(MMU_CTX_CTRL, ctrl ? M_ONE : M_ZERO));
    emit(p, to(word(ALU_PASS_M, L_A, 0, M_ZERO), DEST_M_SPACE, DEST_NPC)); /* native mode, as a kernel runs */
    emit(p, set_m0(2));
    Microinstruction enter = ctx_write(MMU_CTX_STATUS, 0);
    enter.seq = SEQ_NATIVE;
    emit(p, enter);
    p->dispatch[7] = emit(p, to((Microinstruction){.alu = ALU_PASS_L, .a = 3, .mem = MEM_LOAD}, DEST_A, 5));
    p->next++;
    p->dispatch[8] = emit(p, to((Microinstruction){.alu = ALU_PASS_L, .a = 4, .mem = MEM_LOAD}, DEST_A, 5));
    p->next++;
    p->dispatch[9] = emit(p, (Microinstruction){.alu = ALU_PASS_L, .a = 3, .m = M_ONE, .mem = MEM_STORE});
}

static void start(Bench *b, uint32_t ctrl, uint32_t user_pc, uint8_t opcode)
{
    Program empty, p;
    program_init(&empty);
    bench_init(b, &empty);
    assert(cons32_cpu_configure_mmu(b->cpu, CONS32_RAM_BYTES));
    build(&p, ctrl, user_pc);
    assert(cons32_cpu_load_private_program(b->cpu, p.control, p.dispatch));
    cons32_cpu_reset(b->cpu);
    put_word(b->ram, ROOT, LEAF | 1);
    put_word(b->ram, LEAF + 4, 0x8000 | 0xb);
    put_word(b->ram, LEAF + 8, 0x9000 | 0x3);
    put_word(b->ram, 0x8000, opcode);
    put_word(b->ram, 0x9040, DATA_VALUE);
}

/* Saves, restores into a fresh CPU and saves again. The two blocks must agree. */
static void round_trip(const Bench *b, void *copy)
{
    static uint64_t words[CONS32_CPU_SNAPSHOT_WORDS], again[CONS32_CPU_SNAPSHOT_WORDS];
    cons32_cpu_save(b->cpu, words);
    cons32_cpu_init(copy);
    assert(cons32_cpu_restore(copy, words));
    cons32_cpu_save(copy, again);
    for (uint32_t i = 0; i < CONS32_CPU_SNAPSHOT_WORDS; i++) {
        assert(words[i] == again[i]);
    }
}

/* Runs to a stop, checking every edge's snapshot. Returns the edges that latched a table read. */
static uint32_t run_checked(Bench *b)
{
    void *copy = calloc(1, cons32_cpu_size());
    assert(copy);
    uint32_t walks = 0;
    for (uint32_t edge = 0; edge < 400 && run_edges(b, 1) == 1; edge++) {
        walks += ((Cpu *)b->cpu)->bus.purpose == BUS_WALK;
        round_trip(b, copy);
    }
    free(copy);
    return walks;
}

/* The block with MMU word index set to value is refused. The block is left unchanged. */
static void refuse(void *copy, uint64_t *words, uint32_t index, uint64_t value)
{
    uint64_t saved = words[SW_MMU + index];
    words[SW_MMU + index] = value;
    assert(!cons32_cpu_restore(copy, words));
    words[SW_MMU + index] = saved;
}

static void user_load(void)
{
    Bench b;
    start(&b, 1, USER_PC, 7);
    assert(run_checked(&b) > 0);
    assert(bench_observe(&b, CONS32_PHASE) == CONS32_HALTED);
    assert(bench_a(&b, 5) == DATA_VALUE);
    assert(bench_observe(&b, CONS32_USER_MODE) == 1);
    assert(bench_observe(&b, CONS32_MMU_WALK_READS) == 4);
    assert(bench_observe(&b, CONS32_MMU_ROOT) == ROOT && bench_observe(&b, CONS32_MMU_CTRL) == 1);
    uint64_t words[CONS32_CPU_SNAPSHOT_WORDS];
    cons32_cpu_save(b.cpu, words);
    assert(words[SW_MMU] == 1 && words[SW_MMU + 1] == 4096 && words[SW_MMU + 2] == 1);
    assert(words[SW_MMU + 9] == 2 && words[SW_MMU + 10] == 4);
    assert(words[SW_MMU + 16 + 1] == UINT64_C(8) << 16);
    assert(words[SW_MMU + 32 + 2] == UINT64_C(9) << 16);
    void *copy = calloc(1, cons32_cpu_size());
    assert(copy && cons32_cpu_restore(copy, words));
    refuse(copy, words, 3, 0);                                   /* user mode without ENABLE */
    refuse(copy, words, 0, 2);                                   /* present is 0 or 1 */
    refuse(copy, words, 15, 1);                                  /* reserved */
    refuse(copy, words, 32 + 2, words[SW_MMU + 32 + 2] | UINT64_C(1) << 37); /* a cached MISS */
    refuse(copy, words, 16 + 1, words[SW_MMU + 16 + 1] | UINT64_C(4096) << 16); /* frame beyond RAM */
    refuse(copy, words, 11, WALK_LEAF);                          /* a walk without its address */
    assert(cons32_cpu_restore(copy, words));
    free(copy);
    bench_free(&b);
}

/* A data exit leaves through vector 7 with the record of cons32_cpu.sv. */
static void data_exit(uint8_t opcode, uint32_t status, uint32_t va)
{
    Bench b;
    start(&b, 1, USER_PC, opcode);
    run_checked(&b);
    assert(bench_observe(&b, CONS32_PHASE) == CONS32_HALTED);
    assert(bench_observe(&b, CONS32_MICRO_PC) == EXIT_VECTOR);
    assert(bench_observe(&b, CONS32_USER_MODE) == 0 && bench_observe(&b, CONS32_IE) == 0);
    assert(bench_observe(&b, CONS32_MMU_STATUS) == status);
    assert(bench_observe(&b, CONS32_MMU_VA) == va && bench_observe(&b, CONS32_FAULT_ADDRESS) == va);
    assert(bench_observe(&b, CONS32_MMU_PC) == USER_PC && bench_observe(&b, CONS32_FAULT_PC) == USER_PC);
    assert(bench_observe(&b, CONS32_MMU_NEXT) == USER_PC + 2);
    bench_free(&b);
}

/* A fetch exit records the dispatch PC as PC and NEXT. */
static void fetch_exit(uint32_t user_pc, uint8_t opcode, uint32_t status)
{
    Bench b;
    start(&b, 1, user_pc, opcode);
    run_checked(&b);
    assert(bench_observe(&b, CONS32_PHASE) == CONS32_HALTED);
    assert(bench_observe(&b, CONS32_MICRO_PC) == EXIT_VECTOR);
    assert(bench_observe(&b, CONS32_USER_MODE) == 0);
    assert(bench_observe(&b, CONS32_MMU_STATUS) == status);
    assert(bench_observe(&b, CONS32_MMU_VA) == user_pc && bench_observe(&b, CONS32_MMU_PC) == user_pc);
    assert(bench_observe(&b, CONS32_MMU_NEXT) == user_pc);
    bench_free(&b);
}

static void disarmed_enter(void)
{
    Bench b;
    start(&b, 0, USER_PC, 7);
    run_checked(&b);
    assert(bench_observe(&b, CONS32_PHASE) == CONS32_FAULTED);
    assert(bench_observe(&b, CONS32_FAULT) == CONS32_MICRO_TRAP);
    assert(bench_observe(&b, CONS32_USER_MODE) == 0 && bench_observe(&b, CONS32_MMU_WALK_READS) == 0);
    bench_free(&b);
}

void test_mmu_bench(void)
{
    user_load();
    data_exit(8, 0x82, ABSENT_VA);
    data_exit(9, 0x8b, DATA_VA);
    fetch_exit(USER_PC, 0, 0x96);
    fetch_exit(USER_PC, 0x3b, 0x93);
    fetch_exit(DATA_VA & ~UINT32_C(0xfff), 7, 0x93);
    fetch_exit(ABSENT_VA, 7, 0x92);
    disarmed_enter();
}
