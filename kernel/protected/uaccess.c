/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

#include <string.h>

/* Copy-in and copy-out for the services (spec/abi/kernel-v16.md#pointers). The kernel never
 * follows a user pointer physically: each page of a range is translated through the calling
 * process's tables and must be mapped for the user, and writable for a copy-out, before any byte
 * moves. An untouched stack page is mapped here, as the access itself would map it (repair.c).
 * A range that wraps past FFFFFFFF is refused. The sequencer DATA window may disappear
 * during a service. Recheck it under the job lock for each bounded copy. */

static uint32_t need_for(bool write)
{
    return write ? PTE_V | PTE_U | PTE_W : PTE_V | PTE_U;
}

/* Whether the bytes bytes at va are mapped, or now mapped, for the running process with the access
 * asked. */
int32_t user_check(uint32_t va, uint32_t bytes, bool write)
{
    PProcess *process = protected_current();
    uint32_t pages;
    uint32_t i;

    if (bytes == 0) {
        return 0;
    }
    if (process == NULL || bytes - 1u > UINT32_MAX - va) {
        protected_stats.faults++;
        return KERR_FAULT;
    }
    pages = ((va + (bytes - 1u)) >> 12) - (va >> 12) + 1u;
    for (i = 0; i < pages; i++) {
        uint32_t page = (va & PTE_FRAME) + i * PAGE_SIZE;

        if (protected_translate(process, page, need_for(write)) == 0) {
            /* This refuses a page that another thread has just mapped, so only the mapping counts. */
            (void)protected_grow(process, page);
            if (protected_translate(process, page, need_for(write)) == 0) {
                protected_stats.faults++;
                return KERR_FAULT;
            }
        }
    }
    return 0;
}

/* The bytes from va to the end of its page, at most bytes. */
static uint32_t page_part(uint32_t va, uint32_t bytes)
{
    uint32_t left = PAGE_SIZE - (va & (PAGE_SIZE - 1u));

    return bytes < left ? bytes : left;
}

/* Siblings can release heap pages during a copy. Translate and move
 * one bounded chunk under the scheduler lock before allowing revocation. */
static int32_t transfer(void *buffer, uint32_t va, uint32_t bytes, bool write)
{
    PProcess *process = protected_current();
    uint8_t *p = buffer;
    int32_t result = user_check(va, bytes, write);

    while (result == 0 && bytes) {
        uint32_t part = page_part(va, bytes);
        bool revocable = va >= PVA_LEAF_END;
        uint32_t address;

        if (revocable) {
            if (part > 128u) {
                part = 128u;
            }
            kernel_lock();
        }
        address = protected_translate(process, va, need_for(write));
        if (!address) {
            result = KERR_FAULT;
        } else if (write) {
            memcpy((void *)address, p, part);
        } else {
            memcpy(p, (const void *)address, part);
        }
        if (revocable) {
            kernel_unlock();
        }
        p += part;
        va += part;
        bytes -= part;
    }
    return result;
}

int32_t user_copy_in(void *dst, uint32_t va, uint32_t bytes)
{
    return transfer(dst, va, bytes, false);
}

int32_t user_copy_out(uint32_t va, const void *src, uint32_t bytes)
{
    return transfer((void *)src, va, bytes, true);
}

/* Copies the string at va, its NUL included, into dst, max bytes at most, max at least 1, page by
 * page, so a string may end just before an unmapped page. Returns its length, or max when the
 * string is longer than max - 1 bytes: dst then holds its first max - 1 bytes and a NUL. Returns
 * KERR_FAULT when a byte it needs lies in a page the user cannot read. */
int32_t user_string_in(char *dst, uint32_t va, uint32_t max)
{
    uint32_t length = 0;

    while (length + 1u < max) {
        uint32_t part = page_part(va, max - 1u - length);
        if (part > 128u) {
            part = 128u;
        }
        if (user_copy_in(dst + length, va, part) != 0) {
            return KERR_FAULT;
        }
        for (uint32_t i = 0; i < part; i++) {
            if (dst[length] == 0) {
                return (int32_t)length;
            }
            length++;
        }
        va += part;
    }
    dst[length] = 0;
    return (int32_t)max;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
