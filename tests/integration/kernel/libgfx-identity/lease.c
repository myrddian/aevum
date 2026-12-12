/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "lease.h"

#define TELL(value) OK(gfx_palette_set(SIGNAL, value))
#define WAIT(value) CHECK(received(CONS32_SCENE_PALETTE, value))
#define KEY 4u
#define SCENE_ARMED (*(const __device uint32_t *)0xF0263fc8u) /* slot 255, word 2 */

static int32_t paint(void)
{
    Cons32GfxComposition place = {1, 16, 16, {16, 16, 160, 120}, KEY};

    OK(gfx_palette_set(KEY, 0x123456));
    OK(gfx_palette_set(5, 0x887766));
    OK(gfx_scene_compose(&place));
    OK(gfx_fill(0, 0, 640, 480, KEY));
    OK(gfx_present(NULL));
    return 0;
}

/* With no lease, transfer 64 takes slot 32. During the lease it needs a second batch. */
static int32_t fills(void)
{
    for (uint32_t i = 0; i < 64u; i++) {
        OK(gfx_fill(i, 0, 1, 1, KEY));
    }
    return 0;
}

static int32_t boundary(void)
{
    uint32_t fence = 0, seq = *V2_COMMIT_SEQ;

    WAIT(BLOCKED);
    OK(gfx_flush(0, &fence));
    OK(gfx_frame_wait(fence, CONS32_GFX_FRAME_PUBLISHED, FOREVER));
    CHECK(*V2_COMMIT_SEQ == seq + 1u);
    PART(fills());
    OK(gfx_flush(0, &fence));
    OK(gfx_frame_wait(fence, CONS32_GFX_FRAME_PUBLISHED, FOREVER));
    CHECK(*V2_COMMIT_SEQ == seq + 3u);
    TELL(START);
    return 0;
}

static int32_t child(const char *mode, int32_t *id)
{
    bool wide = mode[0] == 'g' && v2_driver();

    if (wide) {
        PART(fills());
    }
    OK(gfx_scene_palette_set(SIGNAL, 0));
    TELL(0);
    *id = TaskRunWith("/BIN/TST/LESSEE", mode, TASK_INTERACTIVE, 0);
    CHECK(*id > 0 && SceneLease(*id) == 0);
    IS(gfx_scene_size(160, 120, 1), CONS32_GFX_REFUSED);
    if (wide) {
        PART(boundary());
    }
    WAIT(READY);
    return 0;
}

/* Keep the renderer busy so the lessee's scene queues before the owner's flip. */
static int32_t prepare(uint32_t *started)
{
    uint32_t fence = 0;

    if (v2_driver()) {
        for (uint32_t i = 0; i < 4u; i++) {
            OK(gfx_fill(0, 0, 640, 480, KEY));
        }
        OK(gfx_flush(0, &fence));
        OK(gfx_frame_wait(fence, CONS32_GFX_FRAME_STARTED, FOREVER));
        *started = *V2_FRAME_STARTED;
    } else {
        OK(gfx_fill(0, 0, 640, 480, KEY));
    }
    OK(gfx_fill(200, 60, 20, 32, 5));
    return 0;
}

static int32_t flip(uint32_t started, uint32_t frames)
{
    uint32_t fence = 0;

    OK(gfx_flush(CONS32_GFX_FLIP, &fence));
    OK(gfx_frame_wait(fence, CONS32_GFX_FRAME_PUBLISHED, FOREVER));
    if (v2_driver()) {
        CHECK(*V2_FRAME_STARTED == started + frames);
    }
    return 0;
}

static int32_t release_conflict(void)
{
    if (v2_driver()) {
        uint32_t fence = 0;
        for (uint32_t i = 0; i < 4u; i++) {
            OK(gfx_fill(0, 0, 640, 480, KEY));
        }
        OK(gfx_flush(0, &fence));
        OK(gfx_frame_wait(fence, CONS32_GFX_FRAME_STARTED, FOREVER));
    }
    TELL(RELEASE);
    if (v2_driver()) {
        WAIT(SUBMITTED);
        OK(gfx_close());
        WAIT(DISCARDED);
        OK(gfx_open(CONS32_GFX_BUFFERED_640, 0));
        TELL(REOPEN);
        PART(paint());
    }
    WAIT(SHOWN);
    return 0;
}

static int32_t session(void)
{
    int32_t id;
    uint32_t started = 0, fence = 0;

    OK(gfx_open(CONS32_GFX_BUFFERED_640, 0));
    PART(paint());
    PART(child("game", &id));
    PART(release_conflict());
    (void)gfx_checkpoint(1);
    PART(prepare(&started));
    TELL(MERGE);
    if (v2_driver()) {
        WAIT(SUBMITTED);
    }
    PART(flip(started, 2u)); /* The live lessee's scene starts before the raster. */
    WAIT(SHOWN);
    (void)gfx_checkpoint(2);
    TELL(RETURN);
    CHECK(TaskWait(id) == 0 && SceneLessee() == 0);

    OK(gfx_scene_size(160, 120, 2));
    OK(gfx_scene_submit(&fence));
    OK(gfx_scene_wait(fence));
    (void)gfx_checkpoint(3);
    PART(child("kill", &id));
    PART(prepare(&started));
    TELL(KILL);
    WAIT(SUBMITTED);
    CHECK(!v2_driver() || SCENE_ARMED == 1);
    CHECK(TaskKill(id) == 0 && SceneLessee() == 0);
    PART(flip(started, 1u)); /* The departed lessee's pending flip was discarded. */
    CHECK(!v2_driver() || SCENE_ARMED == 0);
    (void)gfx_checkpoint(4);
    OK(gfx_close());
    return 0;
}

int32_t main(void)
{
    static int32_t (*const tests[1])(void) = {session};

    return identity_run("lease", tests, 1);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
