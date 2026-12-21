/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

#include <string.h>

/* All view slots fit in one leaf. Its pages belong to the external
 * object, while the leaf belongs to the protected task until it exits. */
bool protected_view(uint32_t va, uint32_t pa, uint32_t bytes, uint32_t flags)
{
    PProcess *process = protected_current();
    uint32_t *entry = (uint32_t *)process->root + (va >> 22);
    uint32_t end = va + bytes;
    uint32_t *leaf;

    if (!bytes || va < 0x30000000u || end > 0x40000000u || end < va ||
        (va >> 22) != ((end - 1u) >> 22) || ((va ^ pa) & (PAGE_SIZE - 1u))) {
        return false;
    }
    if (!*entry) {
        uint32_t page = PagesTake(1u);

        if (!page) {
            return false;
        }
        memset((void *)page, 0, PAGE_SIZE);
        *entry = page | PTE_V;
    }
    leaf = (uint32_t *)(*entry & PTE_FRAME);
    va &= PTE_FRAME;
    pa &= PTE_FRAME;
    while (va < end) {
        leaf[(va >> 12) & 1023u] = pa | flags | PTE_U | PTE_V;
        pa += PAGE_SIZE;
        va += PAGE_SIZE;
    }
    protected_tables_changed();
    return true;
}

void protected_unmap(PProcess *process, uint32_t va, uint32_t bytes)
{
    uint32_t dir = ((uint32_t *)process->root)[va >> 22];

    if (dir) {
        uint32_t *leaf = (uint32_t *)(dir & PTE_FRAME);

        memset(&leaf[(va >> 12) & 1023u], 0, bytes / PAGE_SIZE * sizeof(uint32_t));
        protected_tables_changed();
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
