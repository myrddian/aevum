/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_fixture.h"

#include "../gfx_device.h"

/* BlitWait on a V2 machine (spec/abi/kernel-v9.md#blitwait): 0 at once from a quiet device, 0
 * after a running frame's publication or once an unstarted commit's frame is published, -6 after
 * 64 blanks of a list that runs at every blank, and -6 at once with interrupts off. */
static volatile uint32_t bumps;

static void bumper(void)
{
    for (;;) {
        bumps++;
    }
}

static bool quiet_without_switch(void)
{
    int32_t id = TaskSpawnFn(&bumper, "bumper", TASK_BACKGROUND, 1);

    TaskSleep(1);
    uint32_t before = bumps;
    bool at_once = id > 0 && gfx_device_quiet() && BlitWait() == 0 && bumps == before;
    return TaskKill(id) == 0 && TaskWait(id) == -1 && at_once;
}

static bool after_running_frame(void)
{
    uint32_t published = *AEVUM_GFX2_FRAME_PUBLISHED;

    if (!gfx2_fill_commit(AEVUM_GFX2_ONCE)) {
        return false;
    }
    WaitFrame();
    bool running = !gfx_device_quiet();
    return running && BlitWait() == 0 && *AEVUM_GFX2_FRAME_PUBLISHED == published + 1u;
}

static bool after_unstarted_commit(void)
{
    uint32_t published = *AEVUM_GFX2_FRAME_PUBLISHED;

    gfx2_fill_load();
    *AEVUM_GFX2_CONTROL = AEVUM_GFX2_ONCE;
    *AEVUM_GFX2_COMMIT = 1;
    uint32_t state = AEVUM_GFX2_COMMIT_STATE(*AEVUM_GFX2_STATUS);
    int32_t result = BlitWait();
    bool unstarted = state == AEVUM_GFX2_COMMIT_VALIDATING || state == AEVUM_GFX2_COMMIT_PENDING;
    return unstarted && result == 0 &&
           *AEVUM_GFX2_FRAME_PUBLISHED == published + 1u &&
           *AEVUM_GFX2_FRAME_COMMIT == *AEVUM_GFX2_COMMIT_SEQ;
}

static bool free_running_gives_up(void)
{
    if (!gfx2_fill_commit(0)) {
        return false;
    }
    uint32_t frame = *AEVUM_VIDEO_FRAME;
    bool busy = BlitWait() == KERR_BUSY && *AEVUM_VIDEO_FRAME - frame >= GFX_SETTLE_FRAMES;
    gfx_device_release();
    return busy && gfx_device_settle();
}

static bool interrupts_off_at_once(void)
{
    if (!gfx2_fill_commit(AEVUM_GFX2_ONCE)) {
        return false;
    }
    WaitFrame();
    ProgramLock();
    uint32_t frame = *AEVUM_VIDEO_FRAME;
    int32_t result = BlitWait();
    bool at_once = *AEVUM_VIDEO_FRAME == frame;
    ProgramUnlock();
    return result == KERR_BUSY && at_once && gfx_device_settle();
}

bool test_blit_wait_v2(void)
{
    bool ok = quiet_without_switch() && after_running_frame() && after_unstarted_commit() &&
              free_running_gives_up() && interrupts_off_at_once();
    gfx_device_zero_set();
    return ok;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
