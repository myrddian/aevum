/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

#include <string.h>

/* Sparse user mappings. The first leaf lives in the control run. The job
 * views have their own leaf and lifetime (vxd_dma.c). Only image and heap
 * faults allocate frames here. The task-release hook runs before heap teardown. */
#define RUN_FIRST 0x40000000u
#define RUN_END 0xF0000000u
#define LEAF_BYTES 0x400000u

static uint32_t empty_page(void)
{
    uint32_t page = PagesAlloc(1);

    if (page) {
        memset((void *)page, 0, PAGE_SIZE);
    }
    return page;
}

/* Caller holds the kernel lock from allocation through publication. */
static bool install(PProcess *process, uint32_t va, uint32_t flags, uint32_t source)
{
    uint32_t *dir = (uint32_t *)process->root;
    uint32_t index = va >> 22;
    uint32_t frame = empty_page();
    uint32_t *leaf;

    if (!frame) {
        return false;
    }
    if (!dir[index]) {
        uint32_t page = empty_page();

        if (!page) {
            PagesFree(frame, 1);
            return false;
        }
        dir[index] = page | PTE_V;
    }
    if (source) {
        memcpy((void *)frame, (const void *)source, PAGE_SIZE);
    }
    leaf = (uint32_t *)(dir[index] & PTE_FRAME);
    leaf[(va >> 12) & 1023u] = frame | flags | PTE_V | PTE_U;
    process->resident[index]++;
    protected_tables_changed();
    return true;
}

static bool in_heap(PProcess *process, uint32_t va)
{
    uint32_t i;

    for (i = 0; i < process->count; i++) {
        PRun *run = &process->runs[i];

        if (run->base <= va && va < run->end) {
            return true;
        }
    }
    return false;
}

bool protected_page(PProcess *process, uint32_t va, uint32_t access)
{
    uint32_t flags = PTE_W;
    uint32_t source = 0;
    bool result;

    va &= PTE_FRAME;
    if (va >= process->image && va < process->image_end) {
        uint32_t offset = va - process->image;

        flags = va < process->data ? PTE_X : PTE_W;
        if (offset < process->initialized) {
            source = process->backing + offset;
        }
    } else if (!in_heap(process, va)) {
        return false;
    }
    if ((flags & access) != access) {
        return false;
    }
    kernel_lock();
    result = install(process, va, flags, source);
    kernel_unlock();
    return result;
}

/* Skip holes by directory entry, even for a reservation larger than RAM.
 * The first leaf also holds fixed mappings. Never release it here. */
static void release_pages(PProcess *process, uint32_t va, uint32_t end)
{
    uint32_t *dir = (uint32_t *)process->root;

    while (va < end) {
        uint32_t index = va >> 22;
        uint32_t limit = (index + 1u) * LEAF_BYTES;
        uint32_t *leaf = (uint32_t *)(dir[index] & PTE_FRAME);

        while (process->resident[index] && va < limit && va < end) {
            uint32_t *slot = &leaf[(va >> 12) & 1023u];

            if (*slot) {
                uint32_t page = *slot & PTE_FRAME;

                *slot = 0;
                process->resident[index]--;
                PagesFree(page, 1);
                kernel_window();
            }
            va += PAGE_SIZE;
        }
        if (index && leaf && !process->resident[index]) {
            dir[index] = 0;
            PagesFree((uint32_t)leaf, 1);
        }
        va = limit;
    }
    protected_tables_changed();
}

/* Keep runs sorted, highest first. The first is libc's non-returnable
 * arena. Give back only complete later runs, never individual frames. */
uint32_t protected_reserve(PProcess *process, uint32_t pages)
{
    uint32_t bytes;
    uint32_t end = RUN_END;
    uint32_t i = 0;
    uint32_t j;

    if (!pages || pages > (RUN_END - RUN_FIRST) / PAGE_SIZE || process->count == PHEAP_RUNS) {
        return 0;
    }
    bytes = pages * PAGE_SIZE;
    while (i < process->count && end - process->runs[i].end < bytes) {
        end = process->runs[i].base;
        i++;
    }
    if (end - RUN_FIRST < bytes) {
        return 0;
    }
    kernel_lock();
    for (j = process->count; j > i; j--) {
        process->runs[j] = process->runs[j - 1u];
    }
    process->runs[i].end = end;
    process->runs[i].base = end - bytes;
    process->count++;
    kernel_unlock();
    return end - bytes;
}

void protected_release(PProcess *process, uint32_t base)
{
    uint32_t i;

    for (i = 1; i < process->count; i++) {
        if (process->runs[i].base == base) {
            kernel_lock();
            release_pages(process, base, process->runs[i].end);
            process->count--;
            while (i < process->count) {
                process->runs[i] = process->runs[i + 1u];
                i++;
            }
            kernel_unlock();
            return;
        }
    }
}

void protected_destroy(PProcess *process)
{
    uint32_t i;

    release_pages(process, process->image, process->image_end);
    for (i = 0; i < process->count; i++) {
        release_pages(process, process->runs[i].base, process->runs[i].end);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
