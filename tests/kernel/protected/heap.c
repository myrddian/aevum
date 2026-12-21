/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <kernel.h>
#include <stdlib.h>

/* Ordinary, libc-linked entry. More BSS than the low image window forces
 * relocation across leaves without charging the task for untouched pages. */
static volatile uint32_t sparse[0x100001u];

static volatile uint32_t *shared;
static const volatile int32_t *const thread_id = (const volatile int32_t *)0x00310000u;
static volatile uint32_t *const parent_local = (volatile uint32_t *)0x003C0000u;
static volatile uint32_t *const pairs = (volatile uint32_t *)0x00320000u;

static void worker(void)
{
    volatile uint32_t local = 98;
    uint32_t *small;
    int32_t argc = -1;

    if (*thread_id != TaskId() || TaskArgv(&argc) != NULL || argc != 0) {
        TaskExit(120);
    }

    if (*pairs || *parent_local == 0x42101234u || shared[0] != 23) {
        TaskExit(112);
    }
    *pairs = 55;
    *parent_local = 7;
    small = malloc(64);
    if (!small) {
        TaskExit(113);
    }
    shared[0] = local;
    sparse[20000] = 45;
    shared[0x100000] = 90;
    free(small);
}

static void sleeper(void)
{
    ProgramLock();
    TaskSleep(10000);
}

static int threads(void)
{
    volatile uint32_t local = 0x42101234u;
    int32_t id;

    if (TaskSpawnFn(worker, "system", TASK_SYSTEM, 0) != KERR_INVALID ||
        TaskSpawnFn((void (*)(void))sparse, "data", TASK_INTERACTIVE, 0) != KERR_INVALID) {
        return 114;
    }
    if (TaskRun("/BIN/LS", TASK_RUN_PRIVILEGED | TASK_INTERACTIVE) != KERR_REFUSED ||
        TaskRunWith("/BIN/LS", NULL, TASK_RUN_PRIVILEGED | TASK_INTERACTIVE, 0) != KERR_REFUSED ||
        TaskRunArgs("/BIN/LS", NULL, 0, TASK_RUN_PRIVILEGED | TASK_INTERACTIVE, 0, 0) != KERR_REFUSED) {
        return 120;
    }
    *pairs = 67;
    shared = (volatile uint32_t *)PagesTake(1025);
    if (!shared) {
        return 115;
    }
    shared[0] = 23;
    *parent_local = local;
    id = TaskSpawnFn(worker, "sibling", TASK_INTERACTIVE, 0);
    if (id < 0 || TaskWait(id) != 0 || *thread_id != TaskId() || *thread_id == id) {
        return 116;
    }
    if (*parent_local != local || *pairs != 67 || shared[0] != 98 ||
        shared[0x100000] != 90 || sparse[20000] != 45) {
        return 117;
    }
    PagesGive((uint32_t)shared);
    id = TaskSpawnFn(sleeper, "holder", TASK_INTERACTIVE, 0);
    TaskYield();
    if (id < 0 || TaskKill(id)) {
        return 118;
    }
    ProgramLock();
    ProgramUnlock();
    return TaskSpawnFn(sleeper, "orphan", TASK_BACKGROUND, 0) < 0 ? 119 : 0x600D;
}

int main(void)
{
    KTaskMem mem;
    KMemInfo before;
    KMemInfo after;
    volatile uint32_t *p;
    uint32_t *a;
    uint32_t base;

    if (TaskMem(TaskId(), &mem) || mem.code_base < 0x00400000u || mem.heap_base < 0x80000000u) {
        return 101;
    }
    sparse[0] = 0x13579BDFu;
    if (sparse[0x100000] != 0) {
        return 102;
    }
    sparse[0x100000] = 7;
    a = calloc(2048, sizeof(uint32_t));
    if (!a || a[2047]) {
        return 103;
    }
    a[2047] = 23;
    if (MemInfo(&before)) {
        return 104;
    }
    base = PagesTake(16384);
    if (base < 0x80000000u || MemInfo(&after) || before.pool_pages_used != after.pool_pages_used) {
        return 105;
    }
    p = (volatile uint32_t *)base;
    p[0] = 1;
    p[0x100000] = 2;
    p[0xFFFFFF] = 3;
    if (p[0] != 1 || p[0x100000] != 2 || p[0xFFFFFF] != 3 || a[2047] != 23) {
        return 106;
    }
    if (MemInfo(&after) || after.pool_pages_used > before.pool_pages_used + 6u) {
        return 107;
    }
    PagesGive(base);
    if (MemInfo(&after) || after.pool_pages_used != before.pool_pages_used ||
        MemInfo((KMemInfo *)base) != -14) {
        return 108;
    }
    if (PagesTake(16384) != base || p[0] || p[0x100000] || p[0xFFFFFF]) {
        return 109;
    }
    free(a);
    return sparse[0] == 0x13579BDFu && sparse[0x100000] == 7 ? threads() : 110;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
