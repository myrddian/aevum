/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "lend_fixture.h"

/* The scene lease (spec/abi/kernel-v6.md#the-scene-lease). The V2 device has no scene engine, so
 * the kernel refuses every lease (spec/devices/mister-compact-v2.md). */

static void bystander(void)
{
    for (;;) {
        TaskSleep(10);
    }
}

static volatile int32_t outsider, leased, returned, nobody;

static void owner(void)
{
    int32_t child = TaskSpawnFn(&bystander, "bystander", TASK_BACKGROUND, 1);

    outsider = SceneLease(child);
    GraphicsAcquire();
    leased = SceneLease(child);
    nobody = SceneLessee() == 0;
    returned = SceneReturn();
    TaskKill(child);
    TaskWait(child);
    TaskExit(0);
}

bool test_scene_lease_refused(void)
{
    outsider = leased = returned = nobody = 0;
    lend_fx_run(&owner);
    return outsider == KERR_INVALID && leased == KERR_INVALID && nobody &&
           returned == KERR_NOT_FOUND;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
