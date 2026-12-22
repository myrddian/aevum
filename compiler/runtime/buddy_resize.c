/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include <string.h>

#include "aevum.h"

/* The buddy heap's calloc and realloc (spec/abi/kernel-v2.md#task-heaps). Each holds the heap's
 * lock only while it changes the heap: calloc's clear and realloc's copy run outside it, because
 * the block is the caller's alone once it is taken, and the C library's lock holds interrupts off
 * (spec/abi/kernel-v2.md#program-lock). */

void *aevum_buddy_calloc(AevumBuddy *heap, size_t count, size_t size)
{
    void *p;

    if (size != 0 && count > 0xFFFFFFFFu / size) {
        return NULL;
    }
    heap->lock();
    p = aevum_buddy_alloc(heap, count * size);
    heap->unlock();
    if (p != NULL) {
        memset(p, 0, count * size);
    }
    return p;
}

/* have is the old block's size, and stays 0 for a NULL ptr, a size of 0 or a misuse. The old
 * block stays the caller's until the free that follows the copy. */
void *aevum_buddy_realloc(AevumBuddy *heap, void *ptr, size_t size)
{
    size_t have = 0;
    void *fresh = NULL;

    heap->lock();
    if (ptr == NULL) {
        fresh = aevum_buddy_alloc(heap, size);
    } else if (size == 0) {
        aevum_buddy_free(heap, ptr);
    } else {
        have = aevum_buddy_size(heap, ptr);
        fresh = size <= have ? ptr : have != 0 ? aevum_buddy_alloc(heap, size) : NULL;
    }
    heap->unlock();
    if (have != 0 && fresh != NULL && fresh != ptr) {
        memcpy(fresh, ptr, have);
        heap->lock();
        aevum_buddy_free(heap, ptr);
        heap->unlock();
    }
    return fresh;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
