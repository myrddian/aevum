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
    uint32_t fence;
    OK(gfx_present(&fence));
    CHECK(fence == 1u); /* the session's count of presents, from 1 */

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
    CHECK(fence == 2u);
    OK(gfx_damage_read(areas, AEVUM_GFX_DAMAGE_LIMIT, &count, &generation));
    CHECK(count == 1 && areas[0].width == 4 && areas[0].height == 5);
    return 0;
}

/* A fill is recorded at once, and the admitted operation that the close finds is a present whose
 * frame has been committed. */
static int32_t close_while_busy(void)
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

/* A release takes the display from the session: its present is a conflict and it still closes. */
static int32_t release_present(void)
{
    OK(gfx_open(AEVUM_GFX_BUFFERED_640, 0));
    CHECK(gfx_present_begin() == AEVUM_DEVICE_PENDING);
    *AEVUM_GRAPHICS_RELEASE = 1;
    CHECK(gfx_step(0, 0, 0) == AEVUM_DEVICE_CONFLICT);
    OK(gfx_close());
    return 0;
}

/* The machine's own sizes are the V2 session probe's to check. */
static int32_t caps_arguments(void)
{
    uint32_t words[9] = {9, 9, 9, 9, 9, 9, 9, 9, 9};
    AevumGfxCaps *caps = (AevumGfxCaps *)words;
    CHECK(gfx_caps(NULL) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_caps((AevumGfxCaps *)((uint8_t *)words + 2)) == AEVUM_DEVICE_INVALID);
    CHECK(words[0] == 9 && words[1] == 9);
    OK(gfx_caps(caps));
    CHECK(caps->driver == AEVUM_GFX_DRIVER_V2 && caps->vram >= 16777216u);
    CHECK(caps->tram_output >= 32768u && words[8] == 9);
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
    CHECK(*AEVUM_VIDEO_RASTER == 1);
    int32_t result = caps_arguments();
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
    return release_present();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
