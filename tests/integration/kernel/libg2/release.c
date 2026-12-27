/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "probe.h"

#include <string.h>

/* The release build of LIBG2 (spec/abi/libg2-v1.md#release-and-debug-builds), run as the boot
 * session against build/libg2-core.o: it trusts the program's commands, so a malformed one goes
 * to the device, which stops at it. The screen keeps its picture and the next good submit writes
 * every word of its part. A cycle still ends at the node bound. */

#define FOREVER 0xffffffffu
#define FRONT_INDEX() ((*GFX_STATUS >> 12) & 1u)
#define COMMANDS 6u

static AevumG2Cmd cmds[COMMANDS];
static AevumG2List list;

static void fills(void)
{
    for (uint32_t i = 0; i < COMMANDS; i++) {
        memset(&cmds[i], 0, sizeof(cmds[i]));
        cmds[i].op = AEVUM_G2_OP_FILL;
        cmds[i].x = (int16_t)(20u * i);
        cmds[i].y = 100;
        cmds[i].w = 16;
        cmds[i].h = 16;
        cmds[i].color = 2u + i;
        cmds[i].next = i + 1u < COMMANDS ? &cmds[i + 1u] : NULL;
    }
    list.first = &cmds[0];
}

/* release_bad: the release build sends a bad command as it is. The device stops at it, the wait
 * for its frame ends INVALID and nothing is flipped; the same list mended draws and publishes. */
static int32_t release_bad(void)
{
    uint32_t fence = 0;

    fills();
    OK(g2_submit(&list, AEVUM_G2_FLIP, &fence));
    OK(g2_frame_wait(fence, AEVUM_G2_PUBLISHED, FOREVER));
    uint32_t front = FRONT_INDEX();
    cmds[3].color = 256u;
    AevumDeviceStatus sent = g2_submit(&list, AEVUM_G2_FLIP, &fence);
    AevumDeviceStatus waited = g2_frame_wait(fence, AEVUM_G2_PUBLISHED, FOREVER);
    CHECK(sent == AEVUM_DEVICE_OK && waited == AEVUM_DEVICE_INVALID && FRONT_INDEX() == front);
    fills();
    OK(g2_submit(&list, AEVUM_G2_FLIP, &fence));
    OK(g2_frame_wait(fence, AEVUM_G2_PUBLISHED, FOREVER));
    CHECK(FRONT_INDEX() != front);
    return 0;
}

/* release_cycle: with no node pre-walk a cyclic list still ends, INVALID at the node bound,
 * with nothing committed, within a few blanks. */
static int32_t release_cycle(void)
{
    uint32_t fence = 0;

    fills();
    cmds[COMMANDS - 1u].next = &cmds[0];
    uint32_t sequence = *COMMIT_SEQ;
    uint32_t blank = *AEVUM_VIDEO_FRAME;
    CHECK(g2_submit(&list, AEVUM_G2_FLIP, &fence) == AEVUM_DEVICE_INVALID);
    CHECK(*COMMIT_SEQ == sequence && fence == 0 && *AEVUM_VIDEO_FRAME - blank < 60u);
    return 0;
}

int32_t main(void)
{
    int32_t result = -1;

    if (g2_open(AEVUM_G2_1024, 0) == AEVUM_DEVICE_OK && g2_list_init(&list) == AEVUM_DEVICE_OK) {
        result = release_bad();
    }
    if (result == 0) {
        result = release_cycle();
    }
    if (result != 0) {
        Print("LIBG2 release check %d\n", result);
    } else {
        Print("LIBG2 release checks passed\n");
    }
    for (;;) {
        WaitFrame();
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
