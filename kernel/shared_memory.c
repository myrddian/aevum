/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "ipc.h"

#include <string.h>

/* Pool runs belong to the sharing tasks together. The 32 bits in held[task] make
 * repeated range checks cheap and let a task with no mappings exit in constant time.
 * Only the creator holds the run until it publishes the handle. */
typedef struct SharedBuffer {
    uint32_t base;
    uint32_t size;
    uint32_t holders;
    int32_t handle;
} SharedBuffer;

static SharedBuffer buffers[SHM_CAPACITY];
static uint32_t held[TASK_CAPACITY];
static uint32_t next_buffer = 1;

static void acquire(uint32_t slot)
{
    uint32_t task = sched_current()->entry->id;
    uint32_t bit = 1u << slot;
    if (!(held[task] & bit)) {
        held[task] |= bit;
        buffers[slot].holders++;
    }
}

/* No handle is visible until the contents have been cleared. If killed while clearing,
 * the creator drops the unpublished run through the ordinary task teardown path. */
int32_t ShmCreate(uint32_t bytes)
{
    if (!bytes || bytes > SHM_MAX_BYTES) {
        return KERR_INVALID;
    }
    kernel_lock();
    if (kernel_lock_depth() != 1) {
        kernel_unlock();
        return KERR_BUSY;
    }
    uint32_t slot = 0;
    while (slot < SHM_CAPACITY && buffers[slot].base) {
        slot++;
    }
    if (slot == SHM_CAPACITY || next_buffer > 0x7fffffffu / SHM_CAPACITY) {
        kernel_unlock();
        return KERR_NO_SPACE;
    }
    kernel_window();
    uint32_t pages = (bytes + PAGE_SIZE - 1u) / PAGE_SIZE;
    uint32_t base = PagesAlloc(pages);
    if (!base) {
        kernel_unlock();
        return KERR_NO_SPACE;
    }
    SharedBuffer *b = &buffers[slot];
    b->base = base;
    b->size = bytes;
    acquire(slot);
    int32_t handle = (int32_t)(next_buffer++ * SHM_CAPACITY + slot);
    kernel_unlock();

    /* Keep each block instruction short, as for a virtual console's pixel surface. */
    for (uint32_t at = 0; at < pages * PAGE_SIZE; at += 1024u) {
        uint32_t left = pages * PAGE_SIZE - at;
        memset((void *)(base + at), 0, left < 1024u ? left : 1024u);
    }
    kernel_lock();
    b->handle = handle;
    kernel_unlock();
    return handle;
}

void *ShmMap(int32_t handle, uint32_t offset, uint32_t bytes)
{
    uint32_t slot = (uint32_t)handle % SHM_CAPACITY;
    SharedBuffer *b = &buffers[slot];
    void *result = NULL;

    kernel_lock();
    if (handle > 0 && b->handle == handle && bytes && offset < b->size &&
        bytes <= b->size - offset) {
        acquire(slot);
        result = (void *)(b->base + offset);
    }
    kernel_unlock();
    return result;
}

/* Called with the lock held and exactly one holding by task on slot. */
static void release(uint32_t task, uint32_t slot)
{
    SharedBuffer *b = &buffers[slot];
    held[task] &= ~(1u << slot);
    if (--b->holders == 0) {
        PagesFree(b->base, (b->size + PAGE_SIZE - 1u) / PAGE_SIZE);
        b->base = 0;
        b->handle = 0;
    }
}

int32_t ShmClose(int32_t handle)
{
    uint32_t slot = (uint32_t)handle % SHM_CAPACITY;
    kernel_lock();
    uint32_t task = sched_current()->entry->id;
    if (handle <= 0 || buffers[slot].handle != handle || !(held[task] & (1u << slot))) {
        kernel_unlock();
        return KERR_INVALID;
    }
    release(task, slot);
    kernel_unlock();
    return 0;
}

void shm_task_end(Task *task)
{
    uint32_t id = task->entry->id;
    if (!held[id]) {
        return;
    }
    kernel_window();
    for (uint32_t i = 0; held[id]; i++) {
        if (held[id] & (1u << i)) {
            kernel_window();
            release(id, i);
            kernel_window();
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
