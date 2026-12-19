/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_fixture.h"

#include "../gfx_device.h"

/* The page tracker and device LOST (spec/abi/kernel-v15.md, a prototype of ADR 0070) on a V2
 * machine; both pass at once on V1. The fixture's FILL set covers VRAM pages 60 to 67 hex. The
 * emulator still tests pages itself, so shadow mode, in which every OPEN reaches it, judges the
 * tracker's prediction. GFX_CONTROL bit 3 is the emulator's strobe that raises LOST. */

#define LOCKED_PAGE 0x600000u
#define FREE_PAGE 0x700000u
#define CHUNK 1024u
#define OPEN_LOCKED 4u
#define LOST_TEST 8u
#define TASK_MS 2000u

static volatile int32_t committed;

static void stats(uint32_t *out)
{
    (void)GraphicsLocks(0, out);
}

/* The FILL set committed through the tracker with STOP and ONCE, so it stays PENDING. */
static bool commit_pending(void)
{
    gfx2_fill_load();
    *CONS32_GFX2_CONTROL = CONS32_GFX2_STOP | CONS32_GFX2_ONCE;
    __builtin_di();
    (void)GraphicsCommit();
    __builtin_ei();
    while (CONS32_GFX2_COMMIT_STATE(*CONS32_GFX2_STATUS) == CONS32_GFX2_COMMIT_VALIDATING) {
        TaskYield();
    }
    return CONS32_GFX2_COMMIT_STATE(*CONS32_GFX2_STATUS) == CONS32_GFX2_COMMIT_PENDING;
}

/* One OPEN through the tracker, with interrupts off; an accepted one is aborted. */
static uint32_t open_once(uint32_t vram)
{
    __builtin_di();
    uint32_t result = GraphicsUploadOpen(vram, CHUNK);
    if (result == 0) {
        *CONS32_GFX2_UPLOAD_CONTROL = CONS32_GFX2_UPLOAD_ABORT;
    }
    __builtin_ei();
    return result;
}

static void committer(void)
{
    committed = commit_pending() ? 1 : -1;
    TaskExit(0);
}

static void quiet(void)
{
    gfx_device_release();
    gfx_device_settle_on();
}

/* Another task's set, pending, holds its pages against this task's OPEN: no OPEN is written,
 * and the device, asked in shadow mode, agrees. A free page opens. Released, the set holds
 * nothing. */
bool test_graphics_locks_tasks(void)
{
    uint32_t before[CONS32_LOCKS_STATS], after[CONS32_LOCKS_STATS];

    if (!gfx_device_v2) {
        return true;
    }
    committed = 0;
    int32_t task = TaskSpawnFn(&committer, "committer", TASK_INTERACTIVE, 1);
    bool ran = task > 0 && TaskWait(task) == 0 && committed == 1;
    stats(before);
    *CONS32_GFX2_UPLOAD_DEST = 0;
    bool held = open_once(LOCKED_PAGE) == OPEN_LOCKED && *CONS32_GFX2_UPLOAD_DEST == 0;
    bool free = open_once(FREE_PAGE) == 0;
    (void)GraphicsLocks(1, NULL);
    bool agreed = open_once(LOCKED_PAGE) == OPEN_LOCKED;
    stats(after);
    quiet();
    bool released = open_once(LOCKED_PAGE) == 0;
    return ran && held && free && agreed && released &&
           after[CONS32_LOCKS_SKIPPED] == before[CONS32_LOCKS_SKIPPED] + 1u &&
           after[CONS32_LOCKS_CONFIRMED] == before[CONS32_LOCKS_CONFIRMED] + 1u &&
           after[CONS32_LOCKS_MISSED] == before[CONS32_LOCKS_MISSED] &&
           after[CONS32_LOCKS_UNKNOWN] == before[CONS32_LOCKS_UNKNOWN];
}

/* A LOST is acknowledged once, with STOP and ONCE, and raises the epoch with the owner kept.
 * The tracker is empty after it: the set the emulator still holds pending is no longer predicted,
 * so the OPEN reaches the device, which refuses it, and counts as missed. */
bool test_graphics_lost_v2(void)
{
    uint32_t before[CONS32_LOCKS_STATS], after[CONS32_LOCKS_STATS];

    if (!gfx_device_v2) {
        return true;
    }
    bool pending = commit_pending() && open_once(LOCKED_PAGE) == OPEN_LOCKED;
    uint32_t epoch = GraphicsEpoch();
    stats(before);
    *CONS32_GFX2_CONTROL = CONS32_GFX2_STOP | CONS32_GFX2_ONCE | LOST_TEST;
    bool raised = GraphicsEpoch() == epoch + 1u;
    bool acknowledged = (*CONS32_GFX2_STATUS & CONS32_GFX2_LOST) == 0 &&
                        *CONS32_GFX2_CONTROL == (CONS32_GFX2_STOP | CONS32_GFX2_ONCE);
    bool emptied = open_once(LOCKED_PAGE) == OPEN_LOCKED;
    WaitFrame();
    bool once = GraphicsEpoch() == epoch + 1u;
    stats(after);
    quiet();
    return pending && raised && acknowledged && emptied && once &&
           after[CONS32_LOCKS_LOSTS] == before[CONS32_LOCKS_LOSTS] + 1u &&
           after[CONS32_LOCKS_SKIPPED] == before[CONS32_LOCKS_SKIPPED] &&
           after[CONS32_LOCKS_MISSED] == before[CONS32_LOCKS_MISSED] + 1u;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
