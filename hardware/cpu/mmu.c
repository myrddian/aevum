/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "mmu.h"

#include "fetch.h"
#include "units.h"

#define MMU_OFFSET_MASK UINT32_C(0xfff)
#define MMU_SLOT_MASK UINT32_C(15)
#define MMU_TAG_SHIFT UINT32_C(16)
#define MMU_CTRL_ENABLE UINT32_C(1)
#define MMU_CTRL_FLUSH UINT32_C(2)
#define MMU_WORD_BYTES UINT32_C(4)

void mmu_invalidate(Cpu *cpu)
{
    MmuState *mmu = &cpu->mmu;
    mmu->code_valid = 0;
    mmu->data_valid = 0;
    for (uint32_t slot = 0; slot < MMU_TLB_SLOTS; slot++) {
        mmu->code[slot] = (TlbEntry){0};
        mmu->data[slot] = (TlbEntry){0};
    }
}

void mmu_reset(Cpu *cpu)
{
    MmuState *mmu = &cpu->mmu;
    *mmu = (MmuState){.present = mmu->present, .frame_limit = mmu->frame_limit};
}

/* ROOT must be page aligned inside main RAM. It is checked on every user lookup. */
static bool mmu_root_valid(const MmuState *mmu)
{
    return (mmu->root & MMU_OFFSET_MASK) == 0 && (mmu->root >> MMU_PAGE_SHIFT) < mmu->frame_limit;
}

uint32_t mmu_translate(const Cpu *cpu, bool data, uint32_t va, bool write, uint32_t *physical)
{
    const MmuState *mmu = &cpu->mmu;
    *physical = va;
    if (!mmu->user_mode) {
        return MMU_OK;
    }
    if ((va >> MMU_PAGE_SHIFT) == 0) {
        return MMU_ABSENT;
    }
    if (!mmu_root_valid(mmu)) {
        return MMU_RANGE;
    }
    uint32_t slot = (va >> MMU_PAGE_SHIFT) & MMU_SLOT_MASK;
    uint32_t valid = ((data ? mmu->data_valid : mmu->code_valid) >> slot) & 1u;
    const TlbEntry *entry = data ? &mmu->data[slot] : &mmu->code[slot];
    if (!valid || entry->tag != va >> MMU_TAG_SHIFT) {
        return MMU_MISS;
    }
    if (entry->status != MMU_OK) {
        return entry->status;
    }
    if (write && !entry->writable) {
        return MMU_DENIED;
    }
    *physical = (entry->frame << MMU_PAGE_SHIFT) | (va & MMU_OFFSET_MASK);
    return MMU_OK;
}

bool mmu_fetchable(const Cpu *cpu, uint32_t address)
{
    const MmuState *mmu = &cpu->mmu;
    return !mmu->present || mmu->user_mode || (address >> MMU_PAGE_SHIFT) < mmu->frame_limit ||
           address >= CONS32_ROM_BASE;
}

bool mmu_reads_context(const Cpu *cpu, uint32_t selector)
{
    return cpu->mmu.present && !cpu->mmu.user_mode && selector >= MMU_CTX_ROOT &&
           selector <= MMU_CTX_CTRL;
}

uint32_t mmu_context_read(const Cpu *cpu, uint32_t selector)
{
    const MmuState *mmu = &cpu->mmu;
    switch (selector) {
    case MMU_CTX_ROOT: return mmu->root;
    case MMU_CTX_STATUS: return mmu->trap_status;
    case MMU_CTX_VA: return mmu->trap_va;
    case MMU_CTX_PC: return mmu->trap_pc;
    case MMU_CTX_NEXT: return mmu->trap_next;
    default: return mmu->enabled;
    }
}

/* ENTER: the CTX write itself sets NPC and the privilege, so the next dispatch is the user PC. */
static void mmu_enter(Cpu *cpu, uint32_t pc)
{
    mmu_walk_cancel(cpu);
    fetch_flush(cpu);
    cpu->fetch.npc = pc;
    cpu->fetch.native_mode = 1;
    cpu->mmu.user_mode = 1;
}

void mmu_context_write(Cpu *cpu, uint32_t selector, uint32_t value)
{
    MmuState *mmu = &cpu->mmu;
    if (!mmu->present || mmu->user_mode) {
        return;
    }
    switch (selector) {
    case MMU_CTX_ROOT:
        mmu->root = value;
        mmu_walk_cancel(cpu);
        mmu_invalidate(cpu);
        break;
    case MMU_CTX_CTRL:
        mmu->enabled = value & MMU_CTRL_ENABLE;
        if ((value & MMU_CTRL_FLUSH) != 0 || (value & MMU_CTRL_ENABLE) == 0) {
            mmu_walk_cancel(cpu);
            mmu_invalidate(cpu);
        }
        break;
    case MMU_CTX_STATUS:
        if (mmu->enabled) {
            mmu_enter(cpu, value);
        }
        break;
    default: break;
    }
}

bool mmu_enter_disarmed(const Cpu *cpu, const Microinstruction *ins)
{
    return cpu->mmu.present && !cpu->mmu.enabled && ins->dest_kind == DEST_M_SPACE &&
           ins->dest == DEST_CTX && ins->a == MMU_CTX_STATUS;
}

uint32_t mmu_data_va(const Cpu *cpu, const Microinstruction *ins)
{
    if (ins->m == M_RPOP) {
        return cpu->stack.rsp;
    }
    if (ins->mem == MEM_NONE) {
        return cpu->stack.rsp - MMU_WORD_BYTES;
    }
    uint32_t l = unit_read_l(cpu, ins);
    uint32_t m = unit_read_m(cpu, ins);
    return cons32_alu(ins->alu, l, m, ins->position, ins->width).value;
}

bool mmu_data_write(const Microinstruction *ins)
{
    bool rpush = ins->dest_kind == DEST_M_SPACE && ins->dest == DEST_RPUSH;
    return rpush || ins->mem == MEM_STORE || ins->mem == MEM_STOREB;
}

bool mmu_restricted(uint32_t opcode)
{
    return opcode == 0 || (opcode >= 0x35 && opcode <= 0x3a) || opcode == 0x3c ||
           opcode == 0x3d || opcode == 0x45 || opcode == 0x51;
}

/*
 * Leaving user mode latches the record and clears IE. The walk is cancelled, so a reply requested
 * under user mode never installs, and fetch state gathered through user translation is dropped.
 * Both TLBs survive (ADR 0069).
 */
static void mmu_leave(Cpu *cpu, uint32_t status, uint32_t va, uint32_t pc, uint32_t next)
{
    MmuState *mmu = &cpu->mmu;
    mmu->user_mode = 0;
    mmu->trap_status = status;
    mmu->trap_va = va;
    mmu->trap_pc = pc;
    mmu->trap_next = next;
    cpu->exec.ie = 0;
    mmu_walk_cancel(cpu);
    fetch_flush(cpu);
}

void mmu_data_exit(Cpu *cpu, const Microinstruction *ins, bool bus_error)
{
    uint32_t va = mmu_data_va(cpu, ins);
    bool write = mmu_data_write(ins);
    uint32_t physical = 0;
    uint32_t status = bus_error ? MMU_BUS : mmu_translate(cpu, true, va, write, &physical);
    if (status <= MMU_MISS) {
        status = MMU_BUS;
    }
    ExecutionState *exec = &cpu->exec;
    exec->fault_pc = cpu->fetch.ir_address;
    exec->fault_address = va;
    exec->fault_cause = 0;
    mmu_leave(cpu, MMU_EXIT | (write ? MMU_EXIT_WRITE : 0) | status, va, cpu->fetch.ir_address,
              cpu->fetch.npc);
}

uint32_t mmu_fetch_exit(Cpu *cpu, uint32_t reason, uint32_t va)
{
    uint32_t pc = cpu->fetch.npc;
    ExecutionState *exec = &cpu->exec;
    exec->fault_pc = pc;
    exec->fault_address = va;
    exec->fault_cause = 0;
    mmu_leave(cpu, MMU_EXIT | MMU_EXIT_FETCH | reason, va, pc, pc);
    return MMU_EXIT_VECTOR;
}

void mmu_trap_exit(Cpu *cpu, const Microinstruction *ins)
{
    uint32_t pc = cpu->fetch.ir_address;
    uint32_t write = mmu_data_write(ins) ? MMU_EXIT_WRITE : 0;
    mmu_leave(cpu, MMU_EXIT | write | MMU_REASON_PRIVILEGE, pc, pc, cpu->fetch.npc);
}

void mmu_fault_vector_written(Cpu *cpu, const Microinstruction *ins, uint32_t value)
{
    if (cpu->mmu.user_mode && (value & 1u) == 0) {
        mmu_trap_exit(cpu, ins);
    }
}

uint64_t mmu_observe(const Cpu *cpu, uint32_t signal)
{
    const MmuState *mmu = &cpu->mmu;
    switch (signal) {
    case CONS32_MMU_FRAMES: return mmu->present ? mmu->frame_limit : 0;
    case CONS32_USER_MODE: return mmu->user_mode;
    case CONS32_MMU_ROOT: return mmu->root;
    case CONS32_MMU_CTRL: return mmu->enabled;
    case CONS32_MMU_STATUS: return mmu->trap_status;
    case CONS32_MMU_VA: return mmu->trap_va;
    case CONS32_MMU_PC: return mmu->trap_pc;
    case CONS32_MMU_NEXT: return mmu->trap_next;
    case CONS32_MMU_WALK_READS: return mmu->walk_reads;
    default: return 0;
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
