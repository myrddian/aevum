/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "bench.h"
#include <cons32_gfx2.h>

#define INVALID(call) REQUIRE((call) == CONS32_DEVICE_INVALID)

/* Out-of-range patches cannot reach the frame, upload tracking or the library's gate. */
static int32_t patch_checks(void)
{
    Cons32G2Patch patches[2] = {{254, 15, 42}, {31, 0, 1}};
    OK(g2_open(CONS32_G2_640, 0));
    INVALID(g2_raw_patch(patches, 1));
    OK(g2_raw_begin());
    uint32_t before = CONS32_GFX2_SLOT(254)[15];
    INVALID(g2_raw_patch(patches, 2));
    REQUIRE(CONS32_GFX2_SLOT(254)[15] == before);
    patches[1].slot = 255;
    INVALID(g2_raw_patch(patches, 2));
    patches[1].slot = 32;
    patches[1].word = 16;
    INVALID(g2_raw_patch(patches, 2));
    INVALID(g2_raw_patch(NULL, 1));
    INVALID(g2_raw_patch(patches, 257));
    OK(g2_raw_patch(patches, 1));
    REQUIRE(CONS32_GFX2_SLOT(254)[15] == 42);
    OK(g2_close());
    return 0;
}

static int32_t invalid_edits(void)
{
    Cons32SceneSprite sprite = {0, 0, 1, 2, 2, 0, 0};
    INVALID(scene_scroll(1, 0, 0));
    INVALID(scene_move(128, 0, 0));
    INVALID(scene_move(1, 32768, 0));
    INVALID(scene_sprite(128, &sprite));
    INVALID(scene_sprite(0, &sprite));
    return 0;
}

/* Overlapping bulk, scalar and descriptor edits. The callee consumes the
 * input immediately. A rejected range must not change even its first slot. */
static int32_t moves(void)
{
    uint32_t xy[128];
    for (uint32_t i = 0; i < 128; i++) {
        xy[i] = CONS32_SCENE_XY(i + 2, 9);
    }
    OK(scene_move(0, 1, 8));
    OK(scene_move_many(0, xy, 128));
    xy[0] = CONS32_SCENE_XY(-32768, 32767);
    OK(scene_move_many(125, xy, 3));
    OK(scene_move(126, -15, -9));
    OK(scene_move_many(128, NULL, 0));
    INVALID(scene_move_many(0, NULL, 1));
    INVALID(scene_move_many(0, (const uint32_t *)1, 1));
    INVALID(scene_move_many(129, NULL, 0));
    INVALID(scene_move_many(126, xy, 3));
    INVALID(scene_move_many(1, xy, 0xffffffffu));
    INVALID(scene_move_many(0xffffffffu, xy, 2));
    return 0;
}

static int32_t reuse_queue(void)
{
    uint32_t fence;
    uint32_t xy[2] = {XY(-123, 45), XY(6, -7)};
    /* Change the order of the slots after clearing the queue. */
    OK(scene_move_many(126, xy, 2));
    OK(scene_move(0, 5, 6));
    OK(scene_move_many(126, xy, 2));
    OK(scene_sprite(127, NULL));
    OK(scene_submit(&fence));
    OK(g2_frame_wait(fence, CONS32_G2_PUBLISHED, 1000));
    REQUIRE(CONS32_GFX2_SLOT(40)[0] == XY(5, 6));
    REQUIRE(CONS32_GFX2_SLOT(166)[0] == XY(-123, 45));
    REQUIRE(CONS32_GFX2_SLOT(167)[0] == 0);
    REQUIRE(CONS32_GFX2_SLOT(167)[3] == 0);
    return 0;
}

int32_t scene_checks(const char *test)
{
    static uint8_t tiles[128];
    static uint16_t map[2048];
    Cons32Scene config = {CONS32_G2_640, tiles, 4, 1, 128, 7, {{map, 32, 32, 0, 0}}};
    Cons32SceneSprite sprite = {-1, 0, 0, 2, 2, 1, CONS32_SCENE_FLIP_X};
    uint32_t fence;
    if (!strcmp(test, "patch")) {
        return patch_checks();
    }
    INVALID(scene_submit(&fence));
    INVALID(scene_open(NULL));
    config.tiles = NULL;
    INVALID(scene_open(&config));
    config.tiles = tiles;
    config.layers[0].width = 33;
    INVALID(scene_open(&config));
    config.layers[0].width = 128;
    config.layers[0].height = 128;
    if (!strcmp(test, "space")) {
        REQUIRE(scene_open(&config) == CONS32_DEVICE_NO_SPACE);
        return 0;
    }
    /* A transparent base reveals the backdrop. Negative scroll samples column 63. */
    config.layers[0].width = 64;
    config.layers[0].height = 32;
    map[2 * 64 + 63] = 2;
    memset(tiles + 32, 0x11, 32);
    memset(tiles + 64, 0x22, 32);
    memset(tiles + 96, 0x33, 32);
    OK(scene_open(&config));
    static const uint32_t bank[] = {0x112233, 0x445566, 0x778899};
    OK(g2_palette_set(CONS32_G2_PALETTE_RASTER, 17, bank, 3));
    OK(g2_palette_set(CONS32_G2_PALETTE_RASTER, 7, bank + 1, 1));
    OK(g2_palette_set(CONS32_G2_PALETTE_RASTER, 2, bank, 1));
    REQUIRE(scene_open(&config) == CONS32_DEVICE_BUSY);
    REQUIRE(!invalid_edits());
    OK(scene_scroll(0, -1, 2));
    REQUIRE(!moves());
    OK(scene_sprite(127, &sprite));
    INVALID(scene_submit(NULL));
    OK(scene_submit(&fence));
    OK(g2_frame_wait(fence, CONS32_G2_PUBLISHED, 1000));
    REQUIRE(CONS32_GFX2_SLOT(40)[0] == XY(2, 9));
    REQUIRE(CONS32_GFX2_SLOT(165)[0] == XY(-32768, 32767));
    REQUIRE(CONS32_GFX2_SLOT(166)[0] == XY(-15, -9));
    REQUIRE(CONS32_GFX2_SLOT(167)[0] == XY(-1, 0));
    Print("sc clipped\n");
    GetChar();
    REQUIRE(!reuse_queue());
    OK(scene_close());
    INVALID(scene_close());
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
