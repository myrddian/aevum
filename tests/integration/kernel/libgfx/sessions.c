/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "probe.h"

static void sibling(void)
{
    if (gfx_open(AEVUM_GFX_DIRECT_640, 0) != AEVUM_DEVICE_BUSY ||
        gfx_pixel(0, 0, 1) != AEVUM_DEVICE_INVALID ||
        gfx_close_begin() != AEVUM_DEVICE_INVALID) {
        TaskExit(2);
    }
    TaskExit(17);
}

static int32_t damage_pages(void)
{
    AevumGfxRect areas[AEVUM_GFX_DAMAGE_LIMIT];
    uint32_t count = 99, generation = 99;
    CHECK(gfx_damage_read(areas, 0, &count, &generation) == AEVUM_DEVICE_NO_SPACE);
    CHECK(count == 99 && generation == 99);
    CHECK(gfx_damage_read(areas, AEVUM_GFX_DAMAGE_LIMIT, &count, &count) == AEVUM_DEVICE_INVALID);
    CHECK(count == 99);
    OK(gfx_damage_read(areas, AEVUM_GFX_DAMAGE_LIMIT, &count, &generation));
    CHECK(count == 1 && areas[0].width == 1024u && areas[0].height == 768u);
    OK(gfx_damage_ack(generation));
    CHECK(gfx_damage_ack(generation) == AEVUM_DEVICE_CONFLICT);

    OK(gfx_fill(0, 0, 32, 32, 31));
    V1(PIXEL_1024(31, 31) == 31);
    uint32_t fence;
    uint32_t before = probe_v1() ? *AEVUM_RASTER_FLIPS_1024 : 0;
    OK(gfx_present(&fence));
    /* Under the V2 driver the fence is the session's count of presents, from 1. */
    V1(fence == before + 1u && PIXEL_1024(31, 31) != 31);
    CHECK(probe_v1() || fence == 1u);

    OK(gfx_damage_read(areas, AEVUM_GFX_DAMAGE_LIMIT, &count, &generation));
    CHECK(count == 1 && areas[0].width == 1024u);
    OK(gfx_damage_ack(generation));
    AevumGfxRect mark = {10, 20, 4, 5};
    OK(gfx_damage_add(&mark));
    CHECK(gfx_damage_ack(generation) == AEVUM_DEVICE_CONFLICT);
    OK(gfx_damage_read(areas, AEVUM_GFX_DAMAGE_LIMIT, &count, &generation));
    CHECK(count == 1 && areas[0].x == 10 && areas[0].y == 20);
    OK(gfx_damage_ack(generation));
    OK(gfx_present(&fence));
    V1(PIXEL_1024(31, 31) == 31);
    CHECK(probe_v1() || fence == 2u);
    OK(gfx_damage_read(areas, AEVUM_GFX_DAMAGE_LIMIT, &count, &generation));
    CHECK(count == 1 && areas[0].width == 4 && areas[0].height == 5);
    return 0;
}

/* Under the V2 driver a fill is recorded at once, and the admitted operation that the close
 * finds is a present whose frame has been committed. */
static int32_t close_while_busy_v2(void)
{
    AevumDeviceStatus progress;

    OK(gfx_fill_begin(0, 0, 1024, 768, 29));
    CHECK(gfx_present_begin() == AEVUM_DEVICE_PENDING);
    CHECK(gfx_fill(0, 0, 1, 1, 1) == AEVUM_DEVICE_BUSY);
    CHECK(gfx_close_begin() == AEVUM_DEVICE_PENDING);
    CHECK(gfx_close_begin() == AEVUM_DEVICE_BUSY);
    do {
        progress = gfx_step(0, 0, 0);
        if (progress == AEVUM_DEVICE_PENDING) {
            TaskYield();
        }
    } while (progress == AEVUM_DEVICE_PENDING);
    CHECK(progress == AEVUM_DEVICE_OK);
    return 0;
}

static int32_t close_while_busy(void)
{
    if (!probe_v1()) {
        return close_while_busy_v2();
    }
    uint32_t before = *AEVUM_RASTER_FLIPS_1024;
    CHECK(gfx_fill_begin(0, 0, 1024, 768, 29) == AEVUM_DEVICE_PENDING);
    CHECK(gfx_step(0, 0, 0) == AEVUM_DEVICE_PENDING);
    CHECK((*AEVUM_BLIT_STATUS & AEVUM_BLIT_BUSY) != 0);
    *AEVUM_RASTER_FLIP = AEVUM_BUFFER_1024;
    CHECK((*AEVUM_RASTER_BUFFER_STATUS & AEVUM_BUFFER_PENDING(AEVUM_BUFFER_1024)) != 0);
    CHECK(gfx_close_begin() == AEVUM_DEVICE_PENDING);
    CHECK((*AEVUM_RASTER_BUFFER_STATUS & AEVUM_BUFFER_PENDING(AEVUM_BUFFER_1024)) == 0);
    CHECK((*AEVUM_BLIT_STATUS & AEVUM_BLIT_BUSY) != 0);

    AevumDeviceStatus progress;
    do {
        progress = gfx_step(0, 0, 0);
        if (progress == AEVUM_DEVICE_PENDING) {
            TaskYield();
        }
    } while (progress == AEVUM_DEVICE_PENDING);
    CHECK(progress == AEVUM_DEVICE_OK);
    CHECK(*AEVUM_RASTER_FLIPS_1024 == before);
    CHECK((*AEVUM_BLIT_STATUS & AEVUM_BLIT_BUSY) == 0);
    return 0;
}

static int32_t cancel_external_flip(void)
{
    OK(gfx_open(AEVUM_GFX_BUFFERED_640, AEVUM_GFX_TEXT_OVERLAY));
    CHECK(*AEVUM_MODE == 2);
    CHECK(gfx_present_begin() == AEVUM_DEVICE_PENDING);
    CHECK(gfx_step(0, 0, 0) == AEVUM_DEVICE_PENDING);
    *AEVUM_GRAPHICS_RELEASE = 1;
    CHECK(gfx_step(0, 0, 0) == AEVUM_DEVICE_CONFLICT);
    OK(gfx_close());
    return 0;
}

/* LIBGFX v3's caps on the V1 driver: tile RAM and maps, no output buffers, VRAM or heap. The V2
 * driver's sizes are the machine's, which the V2 session probe checks. */
static int32_t caps_v1(void)
{
    uint32_t words[9] = {9, 9, 9, 9, 9, 9, 9, 9, 9};
    AevumGfxCaps *caps = (AevumGfxCaps *)words;
    CHECK(gfx_caps(NULL) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_caps((AevumGfxCaps *)((uint8_t *)words + 2)) == AEVUM_DEVICE_INVALID);
    CHECK(words[0] == 9 && words[1] == 9);
    OK(gfx_caps(caps));
    if (caps->driver == AEVUM_GFX_DRIVER_V2) {
        CHECK(caps->vram >= 16777216u && caps->tram_output >= 32768u && words[8] == 9);
        return 0;
    }
    CHECK(caps->driver == AEVUM_GFX_DRIVER_V1 && caps->tram_input == 262144u &&
          caps->tram_map == 65536u && caps->tram_output == 0 && caps->vram == 0);
    CHECK(caps->asset_free == 0 && caps->reserved[0] == 0 && caps->reserved[1] == 0);
    CHECK(words[8] == 9);
    return 0;
}

/* LIBGFX v3's frame calls on the V1 driver (ruling L15): the drawing is already done, a fence is
 * the FRAME count at the flush, and a flush with the flip flag is a present begun. */
static int32_t frame_calls_v1(void)
{
    uint32_t words[13] = {9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9};
    AevumGfxFrame *frame = (AevumGfxFrame *)words;
    uint32_t fence = 0;

    CHECK(gfx_frame_status(frame) == AEVUM_DEVICE_INVALID && words[0] == 9);
    OK(gfx_open(AEVUM_GFX_DEFAULT, 0));
    CHECK(gfx_frame_status(NULL) == AEVUM_DEVICE_INVALID);
    OK(gfx_frame_status(frame));
    CHECK(frame->state == 0 && frame->cost == 0 && frame->remaining == 0 && frame->deferred == 0);
    CHECK(frame->streamed == 0 && frame->reserved == 0 && words[12] == 9);

    OK(gfx_wait_frame(NULL));
    OK(gfx_flush(0, &fence));
    CHECK(fence == *AEVUM_VIDEO_FRAME && gfx_flush(2, &fence) == AEVUM_DEVICE_INVALID);
    OK(gfx_frame_wait(fence, AEVUM_GFX_FRAME_STARTED, 0));
    CHECK(gfx_frame_wait(fence + 1u, AEVUM_GFX_FRAME_STARTED, 0) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_frame_wait(fence, 3, 0) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_frame_wait(fence, AEVUM_GFX_FRAME_PUBLISHED, 0) == AEVUM_DEVICE_PENDING);
    OK(gfx_frame_wait(fence, AEVUM_GFX_FRAME_PUBLISHED, 0xffffffffu));
    CHECK(*AEVUM_VIDEO_FRAME == fence + 1u);

    /* The flush and the wait for publication are together gfx_present. */
    uint32_t flips = *AEVUM_RASTER_FLIPS_1024;
    OK(gfx_fill(0, 0, 8, 8, 33));
    OK(gfx_flush(AEVUM_GFX_FLIP, &fence));
    CHECK(gfx_fill(0, 0, 8, 8, 34) == AEVUM_DEVICE_BUSY);
    CHECK(gfx_flush(AEVUM_GFX_FLIP, &fence) == AEVUM_DEVICE_BUSY);
    OK(gfx_frame_wait(fence, AEVUM_GFX_FRAME_STARTED, 0));
    OK(gfx_frame_wait(fence, AEVUM_GFX_FRAME_PUBLISHED, 0xffffffffu));
    CHECK(*AEVUM_RASTER_FLIPS_1024 == flips + 1u && PIXEL_1024(7, 7) != 33);
    OK(gfx_fill(0, 0, 8, 8, 34));
    OK(gfx_frame_status(frame));
    CHECK(frame->issued == fence && frame->started == fence && frame->published == fence);
    OK(gfx_close());
    return 0;
}

int32_t probe_sessions(void)
{
    AevumGfxCaps closed;
    if (!probe_selected("sessions")) {
        return 0;
    }
    CHECK(gfx_caps(&closed) == AEVUM_DEVICE_INVALID);
    uint32_t original_mode = *AEVUM_MODE, original_raster = *AEVUM_VIDEO_RASTER;
    CHECK(gfx_open(AEVUM_GFX_DEFAULT, AEVUM_GFX_TEXT_OVERLAY) == AEVUM_DEVICE_INVALID);
    CHECK(*AEVUM_MODE == original_mode);
    __builtin_di();
    int32_t irq_status = gfx_open_begin(AEVUM_GFX_DEFAULT, 0);
    uint32_t enabled = __builtin_rdctx(7);
    __builtin_ei();
    CHECK(irq_status == AEVUM_DEVICE_BUSY && enabled == 0);
    OK(gfx_open(AEVUM_GFX_DEFAULT, 0));
    int32_t v1 = probe_v1();
    CHECK(*AEVUM_VIDEO_RASTER == 1);
    V1(*AEVUM_RASTER_BUFFER_CONTROL == AEVUM_BUFFER_1024);
    int32_t result = caps_v1();
    if (result) {
        return result;
    }
    int32_t task = TaskSpawnFn(sibling, "gfx-sibling", 1, 0);
    CHECK(task > 0 && TaskWait(task) == 17);
    result = damage_pages();
    if (result) {
        return result;
    }
    result = close_while_busy();
    if (result) {
        return result;
    }
    CHECK(*AEVUM_MODE == original_mode && *AEVUM_VIDEO_RASTER == original_raster);
    CHECK(gfx_caps(&closed) == AEVUM_DEVICE_INVALID);
    /* The V2 driver's frame calls are the V2 core probe's (libgfx-v2/core_frames.c). */
    result = v1 ? frame_calls_v1() : 0;
    if (result) {
        return result;
    }
    return cancel_external_flip();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
