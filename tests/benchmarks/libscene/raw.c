/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "bench.h"

static uint32_t band_rows;

/* Independent hand-written list for this fixture, with preassigned bindings.
 * Two LOADs copy the packed art to input and map TRAM. */
static int32_t load(const Art *art)
{
    uint32_t handle, done, fence;
    Cons32G2Asset asset;
    OK(g2_asset_alloc(sizeof(*art), 0, &handle));
    OK(g2_asset_upload(handle, 0, (const uint8_t *)art, sizeof(*art), &done));
    REQUIRE(done == sizeof(*art));
    OK(g2_asset_info(handle, &asset));
    OK(g2_raw_begin());
    uint32_t tiles[16] = {asset.vram, XY(32, 8), 32, 0x80000003};
    uint32_t maps[16] = {asset.vram + 256, XY(64, 64), 64, 0x80000003};
    uint32_t input[16] = {0, XY(32, 8), 32, 0x80000013};
    uint32_t cells[16] = {0, XY(64, 64), 64, 0x80000023};
    uint32_t load_tiles[16] = {3, 5, 0, 0, 0, 0, XY(32, 8)};
    uint32_t load_maps[16] = {4, 6, 0, 0, 0, 0, XY(64, 64)};
    static const uint32_t list[] = {0x30000020, 0x30000021, 0};
    OK(g2_raw_slot(3, tiles));
    OK(g2_raw_slot(4, maps));
    OK(g2_raw_slot(5, input));
    OK(g2_raw_slot(6, cells));
    OK(g2_raw_slot(32, load_tiles));
    OK(g2_raw_slot(33, load_maps));
    OK(g2_raw_words(0, list, 3));
    OK(g2_raw_commit(0, &fence));
    OK(g2_frame_wait(fence, CONS32_G2_PUBLISHED, 1000));
    OK(g2_asset_free(handle));
    return 0;
}

/* S0 atlas, S1 lower map, S2 upper map. Both maps use the default 32x32
 * control. Load just SCROLL, then draw the corresponding full-screen rectangle. */
static int32_t install(const World *world, uint32_t rows)
{
    uint32_t size = XY(world->width, world->height);
    uint32_t list[] = {0x10000300, 0x10000401, 0x10000502, 0x22010001, rows,       0x13010023,
                       16,         0x11000020, 0x20020000, 0,          size,       0x13010024,
                       16,         0x11000121, 0x20020000, 0,          size,       0x11000122,
                       0x21000030, 0x21000031, 0x21000032, 0x21000033, 0x21000034, 0x21000035,
                       0x21000036, 0x21000037, 0x21000038, 0x21000039, 0x2100003a, 0x2100003b,
                       0x2100003c, 0x2100003d, 0x2100003e, 0x2100003f, 0x23000000, 0};
    static const uint32_t atlas[16] = {0, XY(64, 8), 32, 0x80000012};
    static const uint32_t base[16] = {0, XY(64, 32), 64, 0x80000023};
    static const uint32_t upper[16] = {2048, XY(64, 32), 64, 0x80000023};
    static const uint32_t opaque[16] = {0x20020000, 0x5c000000};
    static const uint32_t keyed[16] = {0x20040000, 0x40080000, 0, 0x5c000000};
    static const uint32_t spr[16] = {0x30000000, 0x40080000, 0, 0x5c000000};
    static const uint32_t zero[16] = {0};
    OK(g2_raw_slot(3, atlas));
    OK(g2_raw_slot(4, base));
    OK(g2_raw_slot(5, upper));
    OK(g2_raw_slot(6, zero));
    OK(g2_raw_slot(32, opaque));
    OK(g2_raw_slot(33, keyed));
    OK(g2_raw_slot(34, spr));
    uint32_t lower_scroll[16] = {world->scroll[0]};
    uint32_t upper_scroll[16] = {world->scroll[1]};
    OK(g2_raw_slot(35, lower_scroll));
    OK(g2_raw_slot(36, upper_scroll));
    for (uint32_t i = 0; i < BALLS; i++) {
        uint32_t sprite[16] = {XY(world->x[i], world->y[i]), 0, 0x01010004, 1};
        OK(g2_raw_slot(48 + i, sprite));
    }
    OK(g2_raw_words(0, list, sizeof(list) / 4));
    return 0;
}

int32_t raw_open(const Art *art, const World *world)
{
    Cons32G2Caps caps;
    OK(g2_open(world->width == 640 ? CONS32_G2_640 : CONS32_G2_1024, 0));
    OK(g2_caps(&caps));
    REQUIRE(!load(art));
    band_rows = caps.tram_output / world->width;
    return install(world, band_rows);
}

int32_t raw_draw(const World *world, uint32_t moving, bool emit, uint32_t *fence)
{
    if (emit) {
        REQUIRE(!install(world, band_rows));
    } else if (moving) {
        Cons32G2Patch patches[2 + BALLS];
        for (uint32_t i = 0; i < 2; i++) {
            patches[i].slot = 35 + i;
            patches[i].word = 0;
            patches[i].value = world->scroll[i];
        }
        for (uint32_t i = 0; i < moving; i++) {
            patches[i + 2].slot = 48 + i;
            patches[i + 2].word = 0;
            patches[i + 2].value = XY(world->x[i], world->y[i]);
        }
        OK(g2_raw_patch(patches, moving + 2));
    }
    OK(g2_raw_commit(CONS32_G2_RAW_FLIP_RASTER, fence));
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
