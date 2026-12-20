/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

/* Only user virtual addresses appear in TaskMem. The private first arena
 * is reserved before entry. libc initializes it on its own first touch. */
static int32_t task_memory(const uint32_t *args)
{
    PProcess *process = protected_current();
    KTaskMem mem;

    if (args[0] != process->task->entry->id) {
        return KERR_REFUSED;
    }
    mem.heap_base = process->runs[0].base;
    mem.heap_pages = (process->runs[0].end - mem.heap_base) / PAGE_SIZE;
    mem.code_base = process->image;
    mem.code_pages = (process->image_end - mem.code_base) / PAGE_SIZE;
    mem.data_limit = PVA_DS_LIMIT;
    mem.data_base = PVA_DS_BASE;
    mem.return_limit = PVA_RS_LIMIT;
    mem.return_base = PVA_RS_BASE;
    return user_copy_out(args[1], &mem, sizeof mem);
}

static int32_t take(const uint32_t *args)
{
    return (int32_t)protected_reserve(protected_current(), args[0]);
}

static int32_t give(const uint32_t *args)
{
    protected_release(protected_current(), args[0]);
    return 0;
}

/* A protected address space has one thread. Retain the lock contract
 * without letting a user task disable scheduling. */
static int32_t enter(const uint32_t *args)
{
    PProcess *process = protected_current();

    (void)args;
    if (process->locks == 16u) {
        TaskExit(KERR_INVALID);
    }
    process->locks++;
    return 0;
}

static int32_t leave(const uint32_t *args)
{
    PProcess *process = protected_current();

    (void)args;
    if (!process->locks) {
        TaskExit(KERR_INVALID);
    }
    process->locks--;
    return 0;
}

const PService protected_memory_services[] = {
    { &TaskMem, 2, false, false, &task_memory },
    { &PagesTake, 1, false, false, &take },
    { &PagesGive, 1, true, false, &give },
    { &ProgramLock, 0, true, false, &enter },
    { &ProgramUnlock, 0, true, false, &leave },
};

const uint32_t protected_memory_count = sizeof protected_memory_services / sizeof protected_memory_services[0];

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
