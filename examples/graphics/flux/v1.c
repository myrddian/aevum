/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "flux.h"

#include <cons32_gfx.h>

static uint32_t linear[8192];
static uint32_t tiles[8192];
static uint16_t cells[1024];

/* V1's 32 by 32 BG1 map spans one whole tile block. Swizzle the same
 * low-nibble-first texture V2 samples directly into 8 by 8 tiles once. */
Cons32DeviceStatus flux_open(bool tunnel)
{
    Cons32GfxComposition whole = {1, 0, 0, {0, 0, 640, 480}, 0};
    if (tunnel || (*CONS32_SYSTEM_FEATURES & 8u) != 0) {
        return CONS32_DEVICE_FAULT_UNAVAILABLE;
    }
    if (FileReadAt(FLUX_ART, (uint8_t *)linear, sizeof(linear), sizeof(flux_tables)) < 0) {
        return CONS32_DEVICE_INVALID;
    }
    for (uint32_t i = 0; i < 1024; i++) {
        cells[i] = (uint16_t)i;
        for (uint32_t y = 0; y < 8; y++) {
            tiles[i * 8 + y] = linear[((i / 32) * 8 + y) * 32 + i % 32];
        }
    }
    TRY(gfx_open(CONS32_GFX_BUFFERED_640, 0));
    TRY(gfx_fill(0, 0, 640, 480, 0));
    TRY(gfx_present(NULL));
    for (uint32_t i = 0; i < 16; i++) {
        TRY(gfx_scene_palette_set(i, flux_tables.palette[i]));
    }
    TRY(gfx_scene_size(640, 480, 0));
    TRY(gfx_scene_compose(&whole));
    TRY(gfx_tile_upload(0, (const uint8_t *)tiles, sizeof(tiles)));
    return gfx_map_upload(1, 0, cells, sizeof(cells));
}

Cons32DeviceStatus flux_submit(uint32_t n, uint32_t *fence)
{
    int32_t m[6];
    flux_matrix(n, m);
    Cons32GfxBackground bg = {
        CONS32_BG_CTRL(1, 0, 0, 0, 0, 1, 1), 0, 0, {m[0], m[1], m[2], m[3]}, m[4], m[5]};
    TRY(gfx_scene_background(1, &bg));
    return gfx_scene_submit(fence);
}

Cons32DeviceStatus flux_wait(uint32_t fence, bool drain)
{
    return gfx_scene_wait(fence);
}

uint32_t flux_cost(void)
{
    return *CONS32_VIDEO_RENDER_EDGES;
}

void flux_close(void)
{
    gfx_close();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
