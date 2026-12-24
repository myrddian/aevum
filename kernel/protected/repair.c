/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

#include <string.h>

/* Resume the faulting instruction only after mapping an allowed page. */
static bool in_range(uint32_t va, uint32_t limit, uint32_t base)
{
    return va >= limit && va < base;
}

/* The syscall path checks permissions again after materializing a page. */
bool protected_grow(PProcess *process, uint32_t va)
{
    uint32_t page;

    if (protected_translate(process, va, PTE_V) != 0) {
        return false;
    }
    if (!in_range(va, PVA_DS_LIMIT, PVA_DS_BASE) && !in_range(va, PVA_RS_LIMIT, PVA_RS_BASE)) {
        if (!protected_page(process, va, 0)) {
            return false;
        }
        protected_stats.repaired++;
        return true;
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

bool protected_repair(PProcess *process)
{
    uint32_t status = process->status;
    uint32_t va = process->frame[PFRAME_FAULT_ADDRESS];
    uint32_t need = PTE_V | PTE_U;

    if ((status & ~(MMU_STATUS_WRITE | MMU_STATUS_FETCH)) != (MMU_STATUS_USER | MMU_KIND_ABSENT)) {
        return false;
    }
    if ((status & MMU_STATUS_FETCH) && (va < process->image || va >= process->data)) {
        return false;
    }
    if ((status & MMU_STATUS_WRITE) && va >= process->image && va < process->data) {
        return false;
    }
    if (status & MMU_STATUS_FETCH) {
        need |= PTE_X;
    } else if (status & MMU_STATUS_WRITE) {
        need |= PTE_W;
    }
    /* Another thread of the program can map the page at any point until protected_grow looks at
     * it, which then refuses. The fault is repaired all the same, so look again after it. */
    return protected_grow(process, va) || protected_translate(process, va, need) != 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
