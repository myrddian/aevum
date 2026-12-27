/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "long_frame.h"

#define FOREVER 0xffffffffu

static int32_t arguments(uint32_t fence)
{
    AevumGfxFrame frame;
    uint32_t f = 0;

    CHECK(gfx_frame_wait(fence + 1u, AEVUM_GFX_FRAME_STARTED, 0) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_frame_wait(fence, 0, 0) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_frame_wait(fence, 3, 0) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_frame_wait(fence, AEVUM_GFX_FRAME_STARTED, 0x80000000u) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_flush(2, &f) == AEVUM_DEVICE_INVALID && f == 0);
    CHECK(gfx_flush(0, (uint32_t *)((uint8_t *)&f + 1)) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_frame_status(NULL) == AEVUM_DEVICE_INVALID);
    /* An empty flush starts nothing and gives the last fence. */
    uint32_t seq = *COMMIT_SEQ;
    OK(gfx_flush(0, &f));
    CHECK(f == fence && *COMMIT_SEQ == seq);
    OK(gfx_frame_status(&frame));
    CHECK(frame.state == 0 && frame.issued == fence && frame.started == fence);
    CHECK(frame.published == fence && frame.cost == *FRAME_COST && frame.remaining == 0);
    CHECK(frame.deferred == 0 && frame.sprites_drawn == 0 && frame.reserved == 0);
    return 0;
}

/* A wait for a frame that draws for longer than the time given is PENDING after that time. */
static int32_t timeout(void)
{
    uint32_t fence = 0;

    OK(long_frame(&fence));
    uint32_t frame = *AEVUM_VIDEO_FRAME;
    CHECK(gfx_frame_wait(fence, AEVUM_GFX_FRAME_PUBLISHED, 50) == AEVUM_DEVICE_PENDING);
    uint32_t waited = *AEVUM_VIDEO_FRAME - frame;
    CHECK(waited >= 3u && waited <= 4u);
    return gfx_frame_wait(fence, AEVUM_GFX_FRAME_PUBLISHED, FOREVER);
}

/* B starts once A has been drawn, whether or not A is on the screen yet. */
static int32_t consecutive(void)
{
    AevumGfxFrame frame;
    uint32_t a, b;

    WaitFrame();
    OK(gfx_flush(AEVUM_GFX_FLIP, &a));
    OK(gfx_frame_wait(a, AEVUM_GFX_FRAME_STARTED, FOREVER));
    OK(long_frame(&b));
    CHECK(*FRAME_COMMIT == b);
    OK(gfx_frame_wait(a, AEVUM_GFX_FRAME_PUBLISHED, FOREVER));
    OK(gfx_frame_wait(a, AEVUM_GFX_FRAME_PUBLISHED, 0));
    CHECK(gfx_frame_wait(b, AEVUM_GFX_FRAME_PUBLISHED, 0) == AEVUM_DEVICE_PENDING);
    OK(gfx_frame_status(&frame));
    CHECK(frame.published == a && frame.started == b);
    return gfx_frame_wait(b, AEVUM_GFX_FRAME_PUBLISHED, FOREVER);
}

/* GRAPHICS_RELEASE does not cancel the frame that is drawing. The session has lost the display, so
 * its wait is a conflict, but the frame is published and nothing starts after it. */
static int32_t released(void)
{
    AevumGfxFrame frame;
    uint32_t fence = 0;

    OK(long_frame(&fence));
    uint32_t started = *FRAME_STARTED, published = *FRAME_PUBLISHED;
    *GRAPHICS_RELEASE = 1u;
    CHECK(gfx_frame_wait(fence, AEVUM_GFX_FRAME_PUBLISHED, FOREVER) == AEVUM_DEVICE_CONFLICT);
    for (uint32_t i = 0; i < 600u && *FRAME_PUBLISHED == published; i++) {
        WaitFrame();
    }
    core_frames(5);
    CHECK(*FRAME_PUBLISHED == published + 1u && *FRAME_STARTED == started && *GFX_CONTROL == 1u);
    OK(gfx_frame_status(&frame));
    CHECK(frame.issued == fence && frame.started == fence && frame.published == fence);
    return 0;
}

int32_t core_frame_calls(void)
{
    uint32_t fence = 0;

    OK(gfx2_idle());
    WaitFrame();
    uint32_t started = *FRAME_STARTED, published = *FRAME_PUBLISHED;
    OK(gfx_flush(AEVUM_GFX_FLIP, &fence));
    CHECK(fence == *COMMIT_SEQ && *GFX_CONTROL == 3u);
    OK(gfx_frame_wait(fence, AEVUM_GFX_FRAME_STARTED, 0));
    CHECK(*FRAME_STARTED == started + 1u);
    OK(gfx_frame_wait(fence, AEVUM_GFX_FRAME_PUBLISHED, FOREVER));
    CHECK(*FRAME_PUBLISHED == published + 1u);
    OK(gfx2_idle());
    CHECK((*GFX_STATUS & 3u) == 0);

    int32_t result = arguments(fence);
    if (result == 0) {
        result = consecutive();
    }
    if (result == 0) {
        result = timeout();
    }
    return result ? result : released();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
