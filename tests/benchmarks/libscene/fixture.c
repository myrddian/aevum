/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "bench.h"

#include <cons32_gfx2.h>

Art art;
World world;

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
static int32_t measure(uint32_t moving, uint32_t frames, bool verify)
{
    uint32_t fence, edges = 0, cost = 0, peak = 0;
    REQUIRE(!bench_draw(0, &fence));
    OK(bench_wait(fence, false));
    uint32_t blank = *CONS32_VIDEO_FRAME;
    for (uint32_t i = 0; i < frames; i++) {
        advance(moving);
        uint32_t start = TimeEdges();
        REQUIRE(!bench_draw(moving, &fence));
        uint32_t elapsed = TimeEdges() - start;
        edges += elapsed;
        if (elapsed > peak) {
            peak = elapsed;
        }
        OK(bench_wait(fence, false));
        cost += *CONS32_GFX2_FRAME_COST;
    }
    uint32_t blanks = *CONS32_VIDEO_FRAME - blank;
    OK(bench_wait(fence, true));
    Print("sc row %u %u %u %u %u %u\n", moving, frames, edges / frames, peak, cost / frames,
          blanks);
    if (verify) {
        GetChar();
    }
    return 0;
}

int32_t bench_run(uint32_t width, const char *mode)
{
    static const uint32_t colors[] = {0,        0x142437, 0x36546a, 0x009999, 0x213b50,
                                      0xff5b48, 0xffcc66, 0x4cdbc1, 0xf9fbff};
    uint32_t frames = strcmp(mode, "check") == 0 ? 4u : 120u;
    bool verify = strcmp(mode, "bench") != 0;
    prepare(width);
    uint32_t start = TimeEdges();
    int32_t status = bench_open();
    uint32_t setup = TimeEdges() - start;
    REQUIRE(status == 0);
    OK(bench_palette(colors));
    Print("sc setup %u\n", setup);
    if (!strcmp(mode, "profile")) {
        /* Start at the same positions as the 16-mover phase. Keep the
         * warm-up and 32 frames together in the monitor's event ring. */
        for (uint32_t i = 0; i < frames; i++) {
            advance(1);
        }
        REQUIRE(!measure(BALLS, 32, false));
        return 0;
    }
    REQUIRE(!measure(0, frames, verify));
    REQUIRE(!measure(1, frames, verify));
    REQUIRE(!measure(BALLS, frames, verify));
    OK(bench_close());
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
