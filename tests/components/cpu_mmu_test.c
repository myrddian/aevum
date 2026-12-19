// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "stack_program.h"
#include "mmu.h"

/* The protected profile's walk rules, lookups, invalidation and configuration
 * (spec/microarchitecture/protected-profile-v1.md). cpu_mmu_bench_test.c runs it. */

#define FRAMES_16_MIB UINT32_C(4096)

static Cpu *protected_cpu(void)
{
    Cpu *cpu = calloc(1, cons32_cpu_size());
    assert(cpu);
    cons32_cpu_init(cpu);
    assert(cons32_cpu_configure_mmu(cpu, CONS32_RAM_BYTES));
    return cpu;
}

static void walk_rules(void)
{
    MmuState mmu = {.present = true, .frame_limit = FRAMES_16_MIB, .walk_state = WALK_DIRECTORY};
    assert(mmu_walk_result(&mmu, true, 0x5001) == MMU_BUS);
    assert(mmu_walk_result(&mmu, false, 0x5000) == MMU_ABSENT);
    assert(mmu_walk_result(&mmu, false, (FRAMES_16_MIB << 12) | 1) == MMU_RANGE);
    assert(mmu_walk_result(&mmu, false, 0x5003) == MMU_DENIED);
    assert(mmu_walk_result(&mmu, false, 0x5801) == MMU_DENIED);
    assert(mmu_walk_result(&mmu, false, 0x5001) == MMU_OK);
    mmu.walk_state = WALK_LEAF;
    mmu.walk_for_data = 1;
    assert(mmu_walk_result(&mmu, false, 0x8007) == MMU_OK);
    assert(mmu_walk_result(&mmu, false, 0x8003) == MMU_OK);
    assert(mmu_walk_result(&mmu, false, 0x8005) == MMU_DENIED); /* U clear */
    assert(mmu_walk_result(&mmu, false, 0x800f) == MMU_DENIED); /* W and X */
    assert(mmu_walk_result(&mmu, false, 0x8013) == MMU_DENIED); /* reserved bit 4 */
    assert(mmu_walk_result(&mmu, false, 0x8b03) == MMU_DENIED);
    mmu.walk_for_data = 0;
    assert(mmu_walk_result(&mmu, false, 0x8003) == MMU_DENIED); /* code without X */
    assert(mmu_walk_result(&mmu, false, 0x800b) == MMU_OK);
}

/* Drives one walk for va through the directory word dir and, when it is valid, the leaf word. */
static void walk(Cpu *cpu, bool data, uint32_t va, uint32_t dir, uint32_t leaf)
{
    mmu_walk_start(cpu, data, va);
    assert(cpu->mmu.walk_state == WALK_DIRECTORY);
    assert(cpu->mmu.walk_address == ((cpu->mmu.root & ~UINT32_C(0xfff)) | (va >> 22) << 2));
    mmu_walk_reply(cpu, false, dir);
    if (cpu->mmu.walk_state == WALK_LEAF) {
        assert(cpu->mmu.walk_address == ((dir & ~UINT32_C(0xfff)) | ((va >> 12) & 0x3ff) << 2));
        mmu_walk_reply(cpu, false, leaf);
    }
    assert(cpu->mmu.walk_state == WALK_IDLE);
}

static void lookups(void)
{
    Cpu *cpu = protected_cpu();
    uint32_t physical = 0;
    assert(mmu_translate(cpu, true, 0x1234, true, &physical) == MMU_OK && physical == 0x1234);
    cpu->mmu.user_mode = 1;
    cpu->mmu.enabled = 1;
    assert(mmu_translate(cpu, true, 0x0ffc, false, &physical) == MMU_ABSENT);
    cpu->mmu.root = 0x4004;
    assert(mmu_translate(cpu, true, 0x1000, false, &physical) == MMU_RANGE);
    cpu->mmu.root = FRAMES_16_MIB << 12;
    assert(mmu_translate(cpu, true, 0x1000, false, &physical) == MMU_RANGE);
    cpu->mmu.root = 0x4000;
    assert(mmu_translate(cpu, true, 0x1000, false, &physical) == MMU_MISS);
    walk(cpu, true, 0x1000, 0x5001, 0x9003);
    assert(mmu_translate(cpu, true, 0x1abc, false, &physical) == MMU_OK && physical == 0x9abc);
    assert(mmu_translate(cpu, true, 0x1abc, true, &physical) == MMU_DENIED);
    assert(mmu_translate(cpu, false, 0x1abc, false, &physical) == MMU_MISS);
    /* Another tag in the same slot misses. A failed walk is cached with its status. */
    assert(mmu_translate(cpu, true, 0x11000, false, &physical) == MMU_MISS);
    walk(cpu, true, 0x11000, 0x5001, 0);
    assert(mmu_translate(cpu, true, 0x11000, false, &physical) == MMU_ABSENT);
    assert(cpu->mmu.data[1].frame == 0 && cpu->mmu.data[1].tag == 1);
    walk(cpu, false, 0x400000, 0, 0);
    assert(mmu_translate(cpu, false, 0x400000, false, &physical) == MMU_ABSENT);
    walk(cpu, true, 0x2000, 0x5001, 0xa007);
    assert(mmu_translate(cpu, true, 0x2ffc, true, &physical) == MMU_OK && physical == 0xaffc);
    free(cpu);
}

static void invalidation(void)
{
    Cpu *cpu = protected_cpu();
    uint32_t physical;
    cpu->mmu.root = 0x4000;
    cpu->mmu.enabled = 1;
    cpu->mmu.user_mode = 1;
    walk(cpu, true, 0x1000, 0x5001, 0x9003);
    walk(cpu, false, 0x2000, 0x5001, 0xa00b);
    mmu_context_write(cpu, MMU_CTX_ROOT, 0x6000); /* ignored in user mode */
    mmu_context_write(cpu, MMU_CTX_CTRL, 0);
    assert(cpu->mmu.root == 0x4000 && cpu->mmu.enabled && cpu->mmu.data_valid && cpu->mmu.code_valid);
    cpu->mmu.user_mode = 0;
    assert(mmu_context_read(cpu, MMU_CTX_ROOT) == 0x4000 && mmu_context_read(cpu, MMU_CTX_CTRL) == 1);
    mmu_context_write(cpu, MMU_CTX_CTRL, 1); /* ENABLE kept without FLUSH: translations stay */
    assert(cpu->mmu.data_valid == 2 && cpu->mmu.code_valid == 4);
    mmu_context_write(cpu, MMU_CTX_CTRL, 3);
    assert(cpu->mmu.data_valid == 0 && cpu->mmu.code_valid == 0 && cpu->mmu.enabled);
    cpu->mmu.user_mode = 1;
    walk(cpu, true, 0x1000, 0x5001, 0x9003);
    cpu->mmu.user_mode = 0;
    mmu_context_write(cpu, MMU_CTX_CTRL, 0);
    assert(cpu->mmu.data_valid == 0 && !cpu->mmu.enabled);
    mmu_context_write(cpu, MMU_CTX_CTRL, 1);
    cpu->mmu.user_mode = 1;
    walk(cpu, true, 0x1000, 0x5001, 0x9003);
    mmu_walk_start(cpu, false, 0x2000);
    cpu->mmu.user_mode = 0;
    mmu_context_write(cpu, MMU_CTX_ROOT, 0x4000); /* the same root still invalidates */
    assert(cpu->mmu.data_valid == 0 && cpu->mmu.walk_state == WALK_IDLE);
    cpu->mmu.user_mode = 1;
    assert(mmu_translate(cpu, true, 0x1000, false, &physical) == MMU_MISS);
    cons32_cpu_reset(cpu);
    assert(cpu->mmu.present && cpu->mmu.frame_limit == FRAMES_16_MIB && !cpu->mmu.user_mode);
    assert(cpu->mmu.root == 0 && !cpu->mmu.enabled && cpu->mmu.data_valid == 0);
    free(cpu);
}

static void restrictions(void)
{
    static const uint8_t restricted[] = {0, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x3c, 0x3d, 0x45, 0x51};
    uint32_t count = 0;
    for (uint32_t opcode = 0; opcode < 256; opcode++) {
        count += mmu_restricted(opcode);
    }
    assert(count == sizeof restricted);
    for (uint32_t i = 0; i < sizeof restricted; i++) {
        assert(mmu_restricted(restricted[i]));
    }
    assert(!mmu_restricted(0x3b) && !mmu_restricted(0x52) && !mmu_restricted(0x34));
    assert(mmu_slot_reason(0x0100) == MMU_REASON_PRIVILEGE);
    assert(mmu_slot_reason(0x51fe) == MMU_REASON_PRIVILEGE && mmu_slot_reason(0x07fe) == MMU_DENIED);
}

static Microinstruction context_write(uint32_t selector, uint32_t m)
{
    return to(word(ALU_PASS_M, L_A, selector, m), DEST_M_SPACE, DEST_CTX);
}

/* The context words of the profile load only into a CPU configured with it. */
static void configuration(void)
{
    Program p;
    program_init(&p);
    emit(&p, context_write(MMU_CTX_ROOT, M_ZERO));
    Microinstruction read = to(word(ALU_PASS_M, L_A, MMU_CTX_NEXT, M_CTX), DEST_A, 1);
    emit(&p, read);
    Cpu *cpu = calloc(1, cons32_cpu_size());
    assert(cpu);
    cons32_cpu_init(cpu);
    assert(!cons32_cpu_load_private_program(cpu, p.control, p.dispatch));
    assert(!cons32_cpu_configure_mmu(cpu, CONS32_RAM_BYTES + 1));
    assert(!cons32_cpu_configure_mmu(cpu, CONS32_RAM_MAX_BYTES + CONS32_RAM_UNIT_BYTES));
    assert(cons32_cpu_observe(cpu, CONS32_MMU_FRAMES) == 0);
    assert(cons32_cpu_configure_mmu(cpu, 2 * CONS32_RAM_BYTES));
    assert(cons32_cpu_observe(cpu, CONS32_MMU_FRAMES) == 2 * FRAMES_16_MIB);
    assert(cons32_cpu_load_private_program(cpu, p.control, p.dispatch));
    assert(!cons32_cpu_configure_mmu(cpu, 0)); /* the loaded store needs the profile */
    p.control[0] = mw(context_write(MMU_CTX_VA, M_ZERO)); /* VA is read-only */
    assert(!cons32_cpu_load_private_program(cpu, p.control, p.dispatch));
    p.control[0] = mw(context_write(30, M_ZERO));
    assert(!cons32_cpu_load_private_program(cpu, p.control, p.dispatch));
    p.control[0] = MICRO_HALT_WORD;
    p.control[1] = MICRO_HALT_WORD;
    assert(cons32_cpu_load_private_program(cpu, p.control, p.dispatch));
    assert(cons32_cpu_configure_mmu(cpu, 0) && cons32_cpu_observe(cpu, CONS32_MMU_FRAMES) == 0);
    cons32_cpu_init(cpu);
    assert(!cpu->mmu.present);
    free(cpu);
}

void test_mmu(void)
{
    walk_rules();
    lookups();
    invalidation();
    restrictions();
    configuration();
}
