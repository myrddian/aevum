/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "mmu.h"

/*
 * Instruction fetch under the protected profile (cons32_fetch.sv). A supervisor fetch outside RAM
 * and ROM and a rejected user translation append a poisoned word without a bus read. A user fetch
 * of the next page waits until the head instruction is long and needs it (need_tail).
 */

#define FETCH_PAGE_MASK UINT32_C(0xfff)
#define FETCH_SLOT_BYTES UINT32_C(2)
#define FETCH_HALF_SHIFT 16u
#define FETCH_HALF_MASK UINT32_C(0xffff)
#define FETCH_OPCODE_MASK UINT32_C(0xff)
#define FETCH_LONG_PREFIX UINT32_C(0xfe)
#define FETCH_BUS_POISON UINT32_C(1)

uint32_t mmu_poison_reason(uint32_t poisoned)
{
    return poisoned == FETCH_BUS_POISON ? MMU_BUS : poisoned;
}

uint32_t mmu_head_reason(const Cpu *cpu)
{
    uint32_t physical;
    if (cpu->fetch.poisoned[0]) {
        return mmu_poison_reason(cpu->fetch.poisoned[0]);
    }
    uint32_t status = mmu_translate(cpu, false, cpu->fetch.npc, false, &physical);
    return status > MMU_MISS ? status : MMU_DENIED;
}

uint32_t mmu_slot_reason(uint32_t slot)
{
    uint32_t low = slot & FETCH_OPCODE_MASK;
    uint32_t opcode = low == FETCH_LONG_PREFIX ? slot >> 8 : low;
    return mmu_restricted(opcode) ? MMU_REASON_PRIVILEGE : MMU_DENIED;
}

static void poison(FetchState *fetch, uint32_t status)
{
    fetch->words[fetch->queued] = 0;
    fetch->poisoned[fetch->queued] = status;
    fetch->queued++;
}

static bool tail_wanted(const FetchState *fetch, uint32_t address)
{
    if (fetch->queued == 0 || (address & FETCH_PAGE_MASK) != 0) {
        return true;
    }
    uint32_t head = fetch->words[0];
    uint32_t slot = (fetch->npc & FETCH_SLOT_BYTES) != 0 ? head >> FETCH_HALF_SHIFT : head & FETCH_HALF_MASK;
    return !fetch->poisoned[0] && (slot & FETCH_OPCODE_MASK) == FETCH_LONG_PREFIX;
}

bool mmu_prefetch_translate(Cpu *cpu, uint32_t *address)
{
    FetchState *fetch = &cpu->fetch;
    if (!mmu_user(cpu)) {
        if (!mmu_fetchable(cpu, *address)) {
            poison(fetch, FETCH_BUS_POISON);
            return false;
        }
        return true;
    }
    if (!tail_wanted(fetch, *address)) {
        return false;
    }
    uint32_t va = *address;
    uint32_t status = mmu_translate(cpu, false, va, false, address);
    if (status == MMU_MISS) {
        mmu_walk_start(cpu, false, va);
        (void)mmu_walk_latch(cpu);
        return false;
    }
    if (status != MMU_OK) {
        poison(fetch, status);
        return false;
    }
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
