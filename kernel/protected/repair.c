/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

#include <string.h>

/* Fault repair (spec/abi/kernel-v17.md, ADR 0073). Every user instruction can be retried at PC
 * after its fault, so the kernel may map the missing page and RESUME. This release repairs one
 * case: a load or store to an absent page inside either stack's range, which make_stacks maps
 * only at the top. The page is taken for the task, so its end frees it, zeroed and mapped
 * writable. */

static bool in_range(uint32_t va, uint32_t limit, uint32_t base)
{
    return va >= limit && va < base;
}

/* Maps the absent stack page that holds va and returns true. Returns false, mapping nothing, when
 * va is outside both stacks, its page is already mapped or no page is left. A system call's
 * pointer into an untouched stack page reaches here too (uaccess.c), as the access would. */
bool protected_grow(PProcess *process, uint32_t va)
{
    uint32_t page;

    if (!in_range(va, PVA_DS_LIMIT, PVA_DS_BASE) && !in_range(va, PVA_RS_LIMIT, PVA_RS_BASE)) {
        return false;
    }
    if (protected_translate(process, va, PTE_V) != 0) {
        return false;
    }
    page = PagesTake(1u);
    if (page == 0) {
        return false;
    }
    memset((void *)page, 0, PAGE_SIZE);
    protected_map(process, va & ~(PAGE_SIZE - 1u), page, PTE_W);
    protected_stats.repaired++;
    return true;
}

/* Repairs process's last exit and returns true when it was a load or store to an absent stack
 * page, so the task retries the same instruction. Returns false for every other exit, so the
 * caller ends the task. */
bool protected_repair(PProcess *process)
{
    if ((process->status & ~MMU_STATUS_WRITE) != (MMU_STATUS_USER | MMU_KIND_ABSENT)) {
        return false; /* a fetch, a denied access or no fault */
    }
    return protected_grow(process, process->frame[PFRAME_FAULT_ADDRESS]);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
