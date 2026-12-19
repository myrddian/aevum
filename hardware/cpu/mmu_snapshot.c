/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "mmu.h"
#include "snapshot.h"

/*
 * The 64 protected-profile words of CPU block v10 (spec/snapshots/format-v21.md). A TLB word packs
 * tag bits 15:0, frame bits 35:16, writable bit 36 and status bits 39:37. An invalid slot is zero.
 * The host-only walk read count is not saved.
 */

enum {
    MW_PRESENT,
    MW_FRAMES,
    MW_USER,
    MW_ENABLED,
    MW_ROOT,
    MW_STATUS,
    MW_VA,
    MW_PC,
    MW_NEXT,
    MW_CODE_VALID,
    MW_DATA_VALID,
    MW_WALK_STATE,
    MW_WALK_DATA,
    MW_WALK_VPN,
    MW_WALK_ADDRESS,
    MW_CODE = 16,
    MW_DATA = MW_CODE + MMU_TLB_SLOTS,
    MW_RESERVED = MW_DATA + MMU_TLB_SLOTS
};

_Static_assert(MW_RESERVED <= SW_MMU_WORDS, "MMU words fit their block");

#define TLB_FRAME_SHIFT 16u
#define TLB_WRITABLE_SHIFT 36u
#define TLB_STATUS_SHIFT 37u
#define TLB_TAG_MASK UINT64_C(0xffff)
#define TLB_FRAME_MASK UINT64_C(0xfffff)
#define TLB_WORD_BITS 40u
#define SLOT_MASK UINT64_C(0xffff)
#define VPN_LIMIT (UINT64_C(1) << 20)
#define STATUS_LIMIT UINT64_C(0xff)
#define PAGE_OFFSET_MASK UINT32_C(0xfff)
#define LEAF_INDEX_MASK UINT32_C(0x3ff)
#define DIRECTORY_SHIFT 10u
#define FULL_LANES UINT32_C(0xf)

static uint64_t pack(TlbEntry entry)
{
    return entry.tag | (uint64_t)entry.frame << TLB_FRAME_SHIFT |
           (uint64_t)entry.writable << TLB_WRITABLE_SHIFT | (uint64_t)entry.status << TLB_STATUS_SHIFT;
}

static TlbEntry unpack(uint64_t word)
{
    return (TlbEntry){.tag = (uint32_t)(word & TLB_TAG_MASK),
                      .frame = (uint32_t)((word >> TLB_FRAME_SHIFT) & TLB_FRAME_MASK),
                      .writable = (uint32_t)((word >> TLB_WRITABLE_SHIFT) & 1u),
                      .status = (uint32_t)(word >> TLB_STATUS_SHIFT)};
}

/* Scalar words 0-14 in order. present is stored as 0 or 1. */
static uint32_t *scalar_field(MmuState *mmu, uint32_t index)
{
    uint32_t *const fields[MW_WALK_ADDRESS + 1] = {
        [MW_FRAMES] = &mmu->frame_limit,
        [MW_USER] = &mmu->user_mode,
        [MW_ENABLED] = &mmu->enabled,
        [MW_ROOT] = &mmu->root,
        [MW_STATUS] = &mmu->trap_status,
        [MW_VA] = &mmu->trap_va,
        [MW_PC] = &mmu->trap_pc,
        [MW_NEXT] = &mmu->trap_next,
        [MW_CODE_VALID] = &mmu->code_valid,
        [MW_DATA_VALID] = &mmu->data_valid,
        [MW_WALK_STATE] = &mmu->walk_state,
        [MW_WALK_DATA] = &mmu->walk_for_data,
        [MW_WALK_VPN] = &mmu->walk_vpn,
        [MW_WALK_ADDRESS] = &mmu->walk_address,
    };
    return fields[index];
}

void mmu_snapshot_save(const Cpu *cpu, uint64_t *words)
{
    MmuState copy = cpu->mmu;
    words[MW_PRESENT] = copy.present;
    for (uint32_t i = MW_FRAMES; i <= MW_WALK_ADDRESS; i++) {
        words[i] = *scalar_field(&copy, i);
    }
    for (uint32_t slot = 0; slot < MMU_TLB_SLOTS; slot++) {
        words[MW_CODE + slot] = pack(copy.code[slot]);
        words[MW_DATA + slot] = pack(copy.data[slot]);
    }
}

void mmu_snapshot_load(Cpu *cpu, const uint64_t *words)
{
    MmuState *mmu = &cpu->mmu;
    *mmu = (MmuState){.present = words[MW_PRESENT] != 0};
    for (uint32_t i = MW_FRAMES; i <= MW_WALK_ADDRESS; i++) {
        *scalar_field(mmu, i) = (uint32_t)words[i];
    }
    for (uint32_t slot = 0; slot < MMU_TLB_SLOTS; slot++) {
        mmu->code[slot] = unpack(words[MW_CODE + slot]);
        mmu->data[slot] = unpack(words[MW_DATA + slot]);
    }
}

/* A cached entry is a success with a frame, or a fault status 2-5 with neither frame nor W. */
static bool tlb_word_fits(uint64_t word, uint64_t valid)
{
    TlbEntry entry = unpack(word);
    if (!valid) {
        return word == 0;
    }
    if ((word >> TLB_WORD_BITS) != 0 || entry.status == MMU_MISS || entry.status > MMU_BUS) {
        return false;
    }
    return entry.status == MMU_OK || (entry.frame == 0 && entry.writable == 0);
}

static bool tlbs_fit(const uint64_t *words)
{
    for (uint32_t slot = 0; slot < MMU_TLB_SLOTS; slot++) {
        if (!tlb_word_fits(words[MW_CODE + slot], (words[MW_CODE_VALID] >> slot) & 1u) ||
            !tlb_word_fits(words[MW_DATA + slot], (words[MW_DATA_VALID] >> slot) & 1u)) {
            return false;
        }
    }
    return true;
}

static bool frames_valid(uint64_t frames)
{
    uint64_t bytes = frames << MMU_PAGE_SHIFT;
    return bytes % CONS32_RAM_UNIT_BYTES == 0 && bytes >= CONS32_RAM_BYTES && bytes <= CONS32_RAM_MAX_BYTES;
}

/* Word 15 and words 48-63 are reserved. A CPU without the profile stores 64 zero words. */
static bool layout_fits(const uint64_t *words)
{
    uint64_t any = words[MW_WALK_ADDRESS + 1];
    for (uint32_t i = 0; i <= MW_WALK_ADDRESS; i++) {
        any |= words[i] >> 32;
    }
    for (uint32_t i = MW_RESERVED; i < SW_MMU_WORDS; i++) {
        any |= words[i];
    }
    for (uint32_t i = 0; words[MW_PRESENT] == 0 && i < SW_MMU_WORDS; i++) {
        any |= words[i];
    }
    return any == 0;
}

bool mmu_snapshot_fits(const uint64_t *words)
{
    if (!layout_fits(words)) {
        return false;
    }
    return words[MW_PRESENT] == 0 || (words[MW_PRESENT] == 1 && frames_valid(words[MW_FRAMES]) && words[MW_USER] <= 1 &&
           words[MW_ENABLED] <= 1 && words[MW_STATUS] <= STATUS_LIMIT && words[MW_CODE_VALID] <= SLOT_MASK &&
           words[MW_DATA_VALID] <= SLOT_MASK && words[MW_WALK_STATE] <= WALK_LEAF && words[MW_WALK_DATA] <= 1 &&
           words[MW_WALK_VPN] < VPN_LIMIT && tlbs_fit(words));
}

bool mmu_snapshot_reset(const uint64_t *words)
{
    uint64_t any = 0;
    for (uint32_t i = MW_USER; i < SW_MMU_WORDS; i++) {
        any |= words[i];
    }
    return any == 0;
}

bool mmu_maps(const Cpu *cpu, bool data, uint32_t va, bool write, uint32_t physical)
{
    uint32_t translated = va;
    return mmu_translate(cpu, data, va, write, &translated) == MMU_OK && translated == physical;
}

/* An idle walker holds no request. A walk belongs to user mode, never to VA page 0, and reads the
 * address its level derives: the directory from ROOT, the leaf from the directory word, which is
 * not kept. */
static bool walk_consistent(const MmuState *mmu)
{
    if (mmu->walk_state == WALK_IDLE) {
        return mmu->walk_for_data == 0 && mmu->walk_vpn == 0 && mmu->walk_address == 0;
    }
    if (!mmu->user_mode || mmu->walk_vpn == 0 || (mmu->walk_address & 3u) != 0) {
        return false;
    }
    if (mmu->walk_state == WALK_DIRECTORY) {
        return mmu->walk_address == ((mmu->root & ~PAGE_OFFSET_MASK) | (mmu->walk_vpn >> DIRECTORY_SHIFT) << 2);
    }
    return (mmu->walk_address & PAGE_OFFSET_MASK) == (mmu->walk_vpn & LEAF_INDEX_MASK) << 2 &&
           (mmu->walk_address >> MMU_PAGE_SHIFT) < mmu->frame_limit;
}

bool mmu_walk_consistent(const Cpu *cpu)
{
    const BusState *bus = &cpu->bus;
    return cpu->mmu.walk_state != WALK_IDLE && bus->command == CONS32_BUS_READ && bus->lanes == FULL_LANES &&
           bus->address == cpu->mmu.walk_address;
}

static bool frames_in_range(const MmuState *mmu)
{
    for (uint32_t slot = 0; slot < MMU_TLB_SLOTS; slot++) {
        if (mmu->code[slot].frame >= mmu->frame_limit || mmu->data[slot].frame >= mmu->frame_limit) {
            return false;
        }
    }
    return true;
}

/* User mode is entered only with ENABLE set, which cannot change there, and only in native mode. */
bool mmu_snapshot_consistent(const Cpu *cpu)
{
    const MmuState *mmu = &cpu->mmu;
    if (!mmu->present) {
        return true;
    }
    if (mmu->user_mode && (!mmu->enabled || !cpu->fetch.native_mode)) {
        return false;
    }
    return walk_consistent(mmu) && frames_in_range(mmu);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
