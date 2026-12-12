/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../integration/kernel/libgfx-v2/scene.h"

/* TimeEdges is the low word of the machine clock. Unsigned differences are exact
 * over these short intervals even across wrap. Timer 0 reloads every 160,000 edges.
 * Submit includes any internal wait for a load-only frame. The final wait is separate. */
static int32_t measure(const char *name, bool warm, uint32_t delay)
{
    Cons32GfxFrame frame;
    uint32_t fence;

    if (warm) {
        OK(gfx_scene_submit(&fence));
        OK(gfx_scene_wait(fence));
    }
    WaitFrame();
    uint32_t origin = TimeEdges();
    while (TimeEdges() - origin < delay) {
    }
    uint32_t blank = *CONS32_VIDEO_FRAME;
    uint32_t started = *FRAME_STARTED;
    uint32_t start = TimeEdges();
    OK(gfx_scene_submit(&fence));
    uint32_t submitted = TimeEdges();
    uint32_t before_wait = *CONS32_VIDEO_FRAME;
    OK(gfx_scene_wait(fence));
    uint32_t published = TimeEdges();
    uint32_t end = *CONS32_VIDEO_FRAME;
    OK(gfx_frame_status(&frame));
    Print("gb %s %u %u %u %u %u %u %u\n", name, frame.streamed, submitted - start,
          published - submitted, before_wait - blank, end - before_wait,
          *FRAME_STARTED - started, frame.cost);
    return 0;
}

static int32_t sprites(uint32_t count, uint32_t side, uint32_t base, uint32_t stride)
{
    Cons32GfxSprite sprite = {0, 0, 0, 0, base, side, side, CONS32_GFX_SPRITE_ENABLE, 0, 1,
                              {65536, 0, 0, 65536}, {0, 0, 0, 0}};

    OK(gfx_sprites_disable(0, 128));
    for (uint32_t i = 0; i < count; i++) {
        sprite.x = (int32_t)(i % 16u) * 36;
        sprite.y = (int32_t)(i / 16u) * 40;
        sprite.tile = base + stride * i;
        OK(gfx_scene_sprite(i, &sprite));
    }
    return 0;
}

/* The same thirty disjoint rows as load_only_frames. Repeat with interrupts
 * masked for just the first admission to expose the load and replan separately. */
static int32_t thirty(uint32_t delay, bool split)
{
    static uint8_t tiles[128];
    uint32_t fence;
    Cons32GfxFrame frame;

    PART(sprites(30, 2, 4200, 24));
    for (uint32_t i = 0; i < 30; i++) {
        OK(gfx_tile_upload(4200 + i * 24, tiles, sizeof(tiles)));
    }
    if (delay) {
        return measure("late30", false, delay);
    }
    if (!split) {
        PART(measure("cold30", false, 0));
        return measure("warm30", false, 0);
    }
    WaitFrame();
    uint32_t start = TimeEdges();
    __builtin_di();
    int32_t status = gfx_scene_submit(&fence);
    __builtin_ei();
    uint32_t issued = TimeEdges();
    CHECK(status == CONS32_DEVICE_BUSY);
    OK(gfx_frame_status(&frame));
    OK(gfx_frame_wait(frame.issued, CONS32_GFX_FRAME_PUBLISHED, 0xffffffffu));
    uint32_t loaded = TimeEdges();
    OK(gfx_frame_status(&frame));
    uint32_t cost = frame.cost;
    uint32_t retry = TimeEdges();
    OK(gfx_scene_submit(&fence));
    uint32_t submitted = TimeEdges();
    OK(gfx_scene_wait(fence));
    uint32_t done = TimeEdges();
    Print("gb split30 plan %u wait %u load_cost %u retry %u wait %u\n",
          issued - start, loaded - issued, cost, submitted - retry, done - submitted);
    return 0;
}

static int32_t run(void)
{
    Cons32GfxBackground bg = {CONS32_BG_CTRL(1, 1, 0, 0, 0, 0, 0), 0, 0,
                              {65536, 0, 0, 65536}, 0, 0};
    OK(gfx_open(CONS32_GFX_BUFFERED_640, 0));
    OK(gfx_scene_size(640, 480, 7));
    OK(gfx_scene_background(0, &bg));
    bg.control = CONS32_BG_CTRL(1, 2, 0, 0, 1, 0, 0);
    OK(gfx_scene_background(1, &bg));
    PART(measure("layers", true, 0));
    PART(sprites(16, 2, 2100, 0));
    PART(measure("sprites16", true, 0));
    PART(sprites(128, 4, 2100, 0));
    PART(measure("sprites128", true, 0));
    /* Two maps, two layer blocks and 22 separate sprite runs fill the 26 slots. */
    PART(sprites(22, 2, 2104, 24));
    PART(measure("extents26", true, 0));
    bg.control = 0;
    OK(gfx_scene_background(0, &bg));
    OK(gfx_scene_background(1, &bg));
    OK(gfx_scene_size(320, 240, 7));
    PART(thirty(0, false));
    PART(thirty(160000u, false));
    PART(thirty(0, true));
    OK(gfx_close());
    return 0;
}

int32_t main(void)
{
    int32_t result = run();
    Print("gb end %d\n", result);
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
