/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "bench.h"

static bool raw;
static bool emit;
static bool bulk;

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

int32_t bench_draw(uint32_t moving, uint32_t *fence)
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

int32_t bench_open(void)
{
    return raw ? raw_open(&art, &world) : builder_open();
}

int32_t bench_palette(const uint32_t *colors)
{
    return g2_palette_set(CONS32_G2_PALETTE_RASTER, 0, colors, 9);
}

int32_t bench_wait(uint32_t fence, bool publish)
{
    return g2_frame_wait(fence, publish ? CONS32_G2_PUBLISHED : CONS32_G2_STARTED, 1000);
}

int32_t bench_close(void)
{
    return raw ? g2_close() : scene_close();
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
        result = bench_run(strcmp(argv[1], "640") == 0 ? 640 : 1024, argv[3]);
    }
    Print("sc result %d\n", result);
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
