/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "mmu.h"

#include "bus_unit.h"
#include "refresh.h"

/*
 * The hardware page walker of cons32_mmu.sv. A user TLB miss captures the VPN and wants the
 * directory word, then the leaf word unless the directory faults. Each read is a full-word
 * BUS_WALK transaction on the CPU bus, latched only on a free bus after the MIR's own access.
 * The result, a success or a fault status, fills the slot of the requesting TLB.
 */

#define WALK_FLAGS_MASK UINT32_C(0xfff)
#define WALK_VALID UINT32_C(1)
#define WALK_USER UINT32_C(2)
#define WALK_WRITE UINT32_C(4)
#define WALK_EXECUTE UINT32_C(8)
#define WALK_LEAF_RESERVED UINT32_C(0xff0)
#define WALK_DIRECTORY_RESERVED UINT32_C(0xffe)
#define WALK_INDEX_MASK UINT32_C(0x3ff)
#define WALK_FULL_LANES UINT32_C(0xf)

void mmu_walk_start(Cpu *cpu, bool data, uint32_t va)
{
    MmuState *mmu = &cpu->mmu;
    if (!mmu->user_mode || mmu->walk_state != WALK_IDLE) {
        return;
    }
    mmu->walk_state = WALK_DIRECTORY;
    mmu->walk_for_data = data;
    mmu->walk_vpn = va >> MMU_PAGE_SHIFT;
    mmu->walk_address = (mmu->root & ~WALK_FLAGS_MASK) | ((va >> 22) << 2);
}

bool mmu_walk_latch(Cpu *cpu)
{
    MmuState *mmu = &cpu->mmu;
    if (cpu->bus.purpose == BUS_WALK) {
        return true;
    }
    if (mmu->walk_state == WALK_IDLE || !bus_free(cpu)) {
        return false;
    }
    if (cpu->list_bus.deny & BUS_DENY_OWN) {
        refresh_note_ready(cpu);
        return false;
    }
    bus_latch(cpu, BUS_WALK, CONS32_BUS_READ, mmu->walk_address, 0, WALK_FULL_LANES);
    mmu->walk_reads++;
    return true;
}

uint32_t mmu_walk_result(const MmuState *mmu, bool error, uint32_t data)
{
    if (error) {
        return MMU_BUS;
    }
    if ((data & WALK_VALID) == 0) {
        return MMU_ABSENT;
    }
    if ((data >> MMU_PAGE_SHIFT) >= mmu->frame_limit) {
        return MMU_RANGE;
    }
    if (mmu->walk_state != WALK_LEAF) {
        return (data & WALK_DIRECTORY_RESERVED) != 0 ? MMU_DENIED : MMU_OK;
    }
    bool reserved = (data & WALK_LEAF_RESERVED) != 0;
    bool both = (data & (WALK_WRITE | WALK_EXECUTE)) == (WALK_WRITE | WALK_EXECUTE);
    bool fetch_denied = !mmu->walk_for_data && (data & WALK_EXECUTE) == 0;
    return reserved || (data & WALK_USER) == 0 || both || fetch_denied ? MMU_DENIED : MMU_OK;
}

static void mmu_walk_clear(MmuState *mmu)
{
    mmu->walk_state = WALK_IDLE;
    mmu->walk_for_data = 0;
    mmu->walk_vpn = 0;
    mmu->walk_address = 0;
}

/* A failed walk keeps only its status. The frame and W bit matter only to a success. */
static void mmu_walk_install(MmuState *mmu, uint32_t status, uint32_t data)
{
    uint32_t slot = mmu->walk_vpn & (MMU_TLB_SLOTS - 1u);
    TlbEntry entry = {.tag = mmu->walk_vpn >> 4, .status = status};
    if (status == MMU_OK) {
        entry.frame = data >> MMU_PAGE_SHIFT;
        entry.writable = (data & WALK_WRITE) != 0;
    }
    if (mmu->walk_for_data) {
        mmu->data[slot] = entry;
        mmu->data_valid |= UINT32_C(1) << slot;
    } else {
        mmu->code[slot] = entry;
        mmu->code_valid |= UINT32_C(1) << slot;
    }
    mmu_walk_clear(mmu);
}

void mmu_walk_reply(Cpu *cpu, bool error, uint32_t data)
{
    MmuState *mmu = &cpu->mmu;
    if (mmu->walk_state == WALK_IDLE) {
        return;
    }
    uint32_t status = mmu_walk_result(mmu, error, data);
    if (mmu->walk_state == WALK_DIRECTORY && status == MMU_OK) {
        mmu->walk_state = WALK_LEAF;
        mmu->walk_address = (data & ~WALK_FLAGS_MASK) | ((mmu->walk_vpn & WALK_INDEX_MASK) << 2);
        return;
    }
    mmu_walk_install(mmu, status, data);
}

void mmu_walk_cancel(Cpu *cpu)
{
    if (cpu->bus.purpose == BUS_WALK) {
        cpu->bus = (BusState){0};
    }
    mmu_walk_clear(&cpu->mmu);
}

void mmu_walk_cancel_code(Cpu *cpu)
{
    if (cpu->mmu.walk_state != WALK_IDLE && !cpu->mmu.walk_for_data) {
        mmu_walk_cancel(cpu);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
