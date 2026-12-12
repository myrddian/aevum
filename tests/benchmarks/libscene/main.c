/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "bench.h"

static Art art;
static World world;
static bool raw;
static bool check;
static bool emit;
static bool bulk;

static void prepare(uint32_t width)
{
    world.width = width;
    world.height = width == 640 ? 480 : 768;
    memset(art.tiles[0], 0x11, 32);
    memset(art.tiles[1], 0x22, 32);
    memset(art.tiles[3], 0x44, 32);
    for (uint32_t i = 4; i < 8; i++) {
        memset(art.tiles[i], 0x55 + 0x11 * (i - 4), 32);
    }
    for (uint32_t i = 0; i < 1024; i++) {
        art.maps[0][i] = ((i + i / 32) % 2) * 3;
        art.maps[1][i] = 1 + (i % 2);
    }
    for (uint32_t i = 0; i < BALLS; i++) {
        world.x[i] = i * (width - 16) / 15;
        world.y[i] = i * (world.height - 16) / 15;
    }
}

static int32_t builder_open(void)
{
    Cons32Scene config = {
        world.width == 640 ? CONS32_G2_640 : CONS32_G2_1024,
        art.tiles[0],
        8,
        2,
        BALLS,
        0,
        {{art.maps[0], 32, 32, 0, CONS32_SCENE_OPAQUE}, {art.maps[1], 32, 32, 0, 0}}};
    OK(scene_open(&config));
    for (uint32_t i = 0; i < BALLS; i++) {
        Cons32SceneSprite sprite = {world.x[i], world.y[i], 4, 2, 2, 0, 0};
        OK(scene_sprite(i, &sprite));
    }
    return 0;
}

static int32_t draw(uint32_t moving, uint32_t *fence)
{
    if (raw) {
        return raw_draw(&world, moving, emit, fence);
    }
    if (moving) {
        OK(scene_scroll(0, world.scroll[0], 0));
        OK(scene_scroll(1, world.scroll[1], 0));
        if (bulk) {
            uint32_t xy[BALLS];
            for (uint32_t i = 0; i < moving; i++) {
                xy[i] = CONS32_SCENE_XY(world.x[i], world.y[i]);
            }
            OK(scene_move_many(0, xy, moving));
        } else {
            for (uint32_t i = 0; i < moving; i++) {
                OK(scene_move(i, world.x[i], world.y[i]));
            }
        }
    }
    OK(scene_submit(fence));
    return 0;
}

static void advance(uint32_t moving)
{
    if (moving) {
        world.scroll[0]++;
        world.scroll[1] += 3;
        for (uint32_t i = 0; i < moving; i++) {
            world.x[i] = (world.x[i] + 1) % (int32_t)world.width;
        }
    }
}

/* Warm the pipeline. Only edits and submission are between the reads of TimeEdges.
 * Each sample begins with a free working bank. Record real cadence separately. */
static int32_t measure(uint32_t moving)
{
    uint32_t fence, edges = 0, cost = 0, peak = 0;
    uint32_t frames = check ? 4 : 120;
    Cons32G2Frame state;
    REQUIRE(!draw(0, &fence));
    OK(g2_frame_wait(fence, CONS32_G2_STARTED, 1000));
    uint32_t blank = *CONS32_VIDEO_FRAME;
    for (uint32_t i = 0; i < frames; i++) {
        advance(moving);
        uint32_t start = TimeEdges();
        REQUIRE(!draw(moving, &fence));
        uint32_t elapsed = TimeEdges() - start;
        edges += elapsed;
        if (elapsed > peak) {
            peak = elapsed;
        }
        OK(g2_frame_wait(fence, CONS32_G2_STARTED, 1000));
        OK(g2_frame_status(&state));
        cost += state.cost;
    }
    uint32_t blanks = *CONS32_VIDEO_FRAME - blank;
    OK(g2_frame_wait(fence, CONS32_G2_PUBLISHED, 1000));
    Print("sc row %u %u %u %u %u %u\n", moving, frames, edges / frames, peak, cost / frames,
          blanks);
    if (check) {
        GetChar();
    }
    return 0;
}

static int32_t run(uint32_t width)
{
    static const uint32_t colors[] = {0,        0x142437, 0x36546a, 0x009999, 0x213b50,
                                      0xff5b48, 0xffcc66, 0x4cdbc1, 0xf9fbff};
    prepare(width);
    uint32_t start = TimeEdges();
    int32_t status = raw ? raw_open(&art, &world) : builder_open();
    uint32_t setup = TimeEdges() - start;
    REQUIRE(status == 0);
    OK(g2_palette_set(CONS32_G2_PALETTE_RASTER, 0, colors, 9));
    Print("sc setup %u\n", setup);
    REQUIRE(!measure(0));
    REQUIRE(!measure(1));
    REQUIRE(!measure(BALLS));
    OK(raw ? g2_close() : scene_close());
    return 0;
}

int main(int argc, char **argv)
{
    int32_t result = 1;
    if (argc == 2) {
        result = scene_checks(argv[1]);
    } else if (argc == 4) {
        bulk = strcmp(argv[2], "bulk") == 0;
        emit = strcmp(argv[2], "emit") == 0;
        raw = emit || strcmp(argv[2], "raw") == 0;
        check = strcmp(argv[3], "check") == 0;
        result = run(strcmp(argv[1], "640") == 0 ? 640 : 1024);
    }
    Print("sc result %d\n", result);
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
