/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "lease.h"

#define TELL(value) OK(gfx_scene_palette_set(SIGNAL, value))
#define WAIT(value) CHECK(received(CONS32_PALETTE, value))

static int32_t lessee_refusals(void)
{
    uint32_t fence = 0;

    IS(gfx_open(CONS32_GFX_DIRECT_640, 0), CONS32_GFX_REFUSED);
    OK(gfx_open(CONS32_GFX_DEFAULT, 0));
    IS(gfx_fill(0, 0, 1, 1, 3), CONS32_GFX_REFUSED);
    IS(gfx_palette_set(4, 0), CONS32_GFX_REFUSED);
    IS(gfx_copper_begin(CONS32_GFX_COPPER_DISPLAY), CONS32_GFX_REFUSED);
    IS(gfx_queue_begin(), CONS32_GFX_REFUSED);
    IS(gfx_present(&fence), CONS32_GFX_REFUSED);
    IS(gfx_flush(CONS32_GFX_FLIP, &fence), CONS32_GFX_REFUSED);
    CHECK(fence == 0);
    return 0;
}

/* The owner's close discards a pending commit. The working scene stays armed and is
 * carried by its next open. V1 publishes its scene directly. */
static int32_t released(uint32_t first)
{
    uint32_t fence = 0;

    OK(gfx_scene_size(160, 120, 4));
    WAIT(RELEASE);
    if (v2_driver()) {
        /* READY follows publication. The owner now keeps the renderer busy. */
        OK(gfx_frame_wait(first, CONS32_GFX_FRAME_PUBLISHED, 0));
    } else {
        WaitFrame();
    }
    OK(gfx_scene_submit(&fence));
    if (v2_driver()) {
        IS(gfx_frame_wait(fence, CONS32_GFX_FRAME_STARTED, 0), CONS32_DEVICE_PENDING);
        TELL(SUBMITTED);
        IS(gfx_frame_wait(fence, CONS32_GFX_FRAME_PUBLISHED, 1000), CONS32_DEVICE_CONFLICT);
        TELL(DISCARDED);
        WAIT(REOPEN);
    }
    OK(gfx_scene_wait(fence));
    TELL(SHOWN);
    return 0;
}

static int32_t pending_kill(void)
{
    uint32_t fence = 0;

    OK(gfx_scene_size(80, 60, 1));
    TELL(READY);
    WAIT(KILL);
    if (v2_driver()) {
        OK(gfx_scene_submit(&fence));
        IS(gfx_frame_wait(fence, CONS32_GFX_FRAME_STARTED, 0), CONS32_DEVICE_PENDING);
    }
    TELL(SUBMITTED);
    for (;;) {
        WaitFrame();
    }
}

static int32_t run(bool kill)
{
    uint32_t fence = 0;
    for (uint32_t i = 0; i < 120u && SceneLessee() != TaskId(); i++) {
        WaitFrame();
    }
    CHECK(SceneLessee() == TaskId());
    PART(lessee_refusals());
    OK(gfx_scene_palette_set(1, 0x902010));
    OK(gfx_scene_palette_set(2, 0x20a040));
    OK(gfx_scene_palette_set(3, 0xa020c0));
    OK(gfx_scene_palette_set(4, 0xe08020));
    if (kill) {
        return pending_kill();
    }
    OK(gfx_scene_size(160, 120, 1));
    if (v2_driver()) {
        /* The owner's 64th transfer still occupies the first sprite slot. */
        IS(gfx_scene_submit(&fence), CONS32_DEVICE_BUSY);
        CHECK(fence == 0);
        TELL(BLOCKED);
        WAIT(START);
    }
    OK(gfx_scene_submit(&fence));
    if (v2_driver()) {
        OK(gfx_frame_wait(fence, CONS32_GFX_FRAME_PUBLISHED, FOREVER));
    } else {
        OK(gfx_scene_wait(fence));
    }
    TELL(READY);
    PART(released(fence));
    OK(gfx_scene_size(160, 120, 3));
    WAIT(MERGE);
    OK(gfx_scene_submit(&fence));
    if (v2_driver()) {
        TELL(SUBMITTED);
    }
    OK(gfx_scene_wait(fence));
    TELL(SHOWN);
    WAIT(RETURN);
    CHECK(SceneReturn() == 0);
    IS(gfx_scene_poll(fence), CONS32_DEVICE_CONFLICT);
    if (v2_driver()) {
        Cons32GfxFrame frame;
        IS(gfx_frame_status(&frame), CONS32_DEVICE_CONFLICT);
        IS(gfx_frame_wait(fence, CONS32_GFX_FRAME_STARTED, 0), CONS32_DEVICE_CONFLICT);
    }
    IS(gfx_scene_size(32, 32, 0), CONS32_DEVICE_CONFLICT);
    OK(gfx_close());
    return 0;
}

int32_t main(int32_t argc, char **argv)
{
    int32_t result = run(argc > 1 && argv[1][0] == 'k');

    if (result != 0) {
        Print("GFXID lessee stopped at line %d\n", result);
    }
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
