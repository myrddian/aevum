/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "copblit_v2.h"

#include "../display_moves.h"
#include "../mesh.h"

#include <cons32_gfx_values.h>

/* The display Copper list, committed once with g2_copper_commit. It is the V1 demo's
 * (display_moves.c) with the scene's moves turned into the raster's: the logo's colours are
 * raster entries LOGO_INDEX + 1 to + 3, and the scene's backdrop and its presentation control
 * have no counterpart, since the logo is keyed into the raster. The logo's wobble, the scene
 * Copper's BG0 scroll on each logo row on V1, is region 1's scroll once a frame here: a commit of
 * the whole list with a move for each logo row costs more than a frame of CPU edges, about
 * 150,000 to write plus the wait for its latch, so the V2 demo sways the logo as one. */

#define MOVES_MAX 1023u
#define LOGO_REGION 1u

static uint32_t moves[2u * MOVES_MAX];
static uint32_t count;

static bool append(uint32_t line, uint32_t target, uint32_t value)
{
    if (count == MOVES_MAX) {
        return false;
    }
    moves[2u * count] = CONS32_COPPER_MOVE(line, target);
    moves[2u * count + 1u] = value;
    count++;
    return true;
}

/* One of the V1 list's moves, turned into the raster's or dropped. */
static bool convert(uint32_t line, uint32_t target, uint32_t value)
{
    uint32_t scene = CONS32_COPPER_SCENE_RGB(0);

    if (target == CONS32_COPPER_PRESENT_CONTROL || target == scene) {
        return true;
    }
    if (target > scene && target <= CONS32_COPPER_SCENE_RGB(3)) {
        target = CONS32_COPPER_RASTER_RGB(LOGO_INDEX + (target - scene));
    }
    return append(line, target, value);
}

/* The raster palette both V2 paths load before their Copper list: the sky, stage line, spark,
 * shadow and logo entries, then the octahedron's faces at 16 to 23. The Copper's moves change
 * some of these per line; the rest stand as loaded. */
static const uint32_t palette[24] = {
    0x17122d, 0x301b47, 0xfdc799, 0xbbaddd, 0x100d22, 0x93f3f5, 0x93f3f5, 0x251b42,
    0xffe7a3, 0, 0, 0, 0, 0, 0, 0,
    0xff7d43, 0xf7c475, 0x526be0, 0x8e88ff, 0xe74472, 0xac427d, 0xa7fff2, 0x37b8b2,
};

Cons32DeviceStatus demo2_palette(void)
{
    return g2_palette_set(CONS32_G2_PALETTE_RASTER, 0, palette, 24u);
}

Cons32DeviceStatus demo2_copper(void)
{
    count = 0;
    if (!demo_display_moves(&convert)) {
        return CONS32_DEVICE_INVALID;
    }
    return g2_copper_commit(moves, count);
}

/* Region 1 over the logo, its scroll frame `frame`'s offset of the V1 wobble's top row, rotated
 * into the region's width, so the logo sways. */
Cons32DeviceStatus demo2_wobble(uint32_t frame)
{
    int32_t offset = demo_sine(7 * frame) / 32;
    Cons32G2Region r = {LOGO_X, LOGO_Y, LOGO_WIDTH, LOGO_HEIGHT, LOGO_X, LOGO_Y, 0, 0};

    r.scroll_x = (uint32_t)((LOGO_WIDTH - offset) % LOGO_WIDTH);
    return g2_region_set(LOGO_REGION, &r);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
