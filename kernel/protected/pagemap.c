/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

/* A process's two-level tables (fpga/processor/split/mmu.md#transactions): a directory entry
 * holds a leaf table's base and V, a leaf entry a frame's base and X, W, U and V. Every page is
 * in the first 4 MiB. All are mapped at load but a stack's lower pages, which are added while the
 * process runs (repair.c); none is ever removed before the process ends. Every edit is followed
 * by protected_tables_changed, so the next entry writes ROOT, which empties both TLBs. */

/* Maps the user page at va to the frame at pa with flags, PTE_V and PTE_U included. W and X
 * together are refused, as the MMU refuses them. */
void protected_map(PProcess *process, uint32_t va, uint32_t pa, uint32_t flags)
{
    uint32_t *leaf = (uint32_t *)process->leaf;

    if (va < 2u * PAGE_SIZE || va >= PVA_LEAF_END || (va | pa) % PAGE_SIZE != 0 ||
        (flags & (PTE_W | PTE_X)) == (PTE_W | PTE_X) || pa >= RAM_END) {
        Panic("protected_map: a bad mapping");
    }
    leaf[va / PAGE_SIZE] = pa | flags | PTE_U | PTE_V;
    protected_tables_changed();
}

/* The physical address of va in process, or 0 when its page is not mapped with every bit of
 * need. This is the hardware walk in software: the directory, then the leaf, then the frame, which
 * must lie in RAM. Virtual page zero never maps. */
uint32_t protected_translate(const PProcess *process, uint32_t va, uint32_t need)
{
    uint32_t directory = ((const uint32_t *)process->root)[va >> 22];
    uint32_t entry;
    uint32_t frame;

    if (va < PAGE_SIZE || (directory & PTE_V) == 0) {
        return 0;
    }
    entry = ((const uint32_t *)(directory & PTE_FRAME))[(va >> 12) & 0x3FFu];
    frame = entry & PTE_FRAME;
    if ((entry & need) != need || frame >= RAM_END) {
        return 0;
    }
    return frame | (va & (PAGE_SIZE - 1u));
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
