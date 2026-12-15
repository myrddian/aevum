/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "tiles.h"
#include "view.h"
#include <cons32_gfx.h>
#include <stddef.h>
#include <string.h>

/* 19 original metatiles followed by 16 animated rotors, retained in VRAM. */
enum { SIDE = 32, COLUMNS = 8, PITCH = SIDE * COLUMNS, GEARS = 19 };
static uint32_t atlas;
static uint8_t floor_cells[FLOOR_CELLS];
static bool refresh;
static uint32_t last_phase;

typedef struct Piece {
    int x, y, art;
} Piece;

static Piece objects[2], last[2];

bool rm_atlas(const uint8_t *tiles, const uint8_t *gears, const uint32_t *palette)
{
    static uint32_t bytes[5 * SIDE * PITCH / 4];
    for (uint32_t i = 0; i < 32; i++) {
        if (gfx_palette_set(64 + i, palette[i % 16]) != CONS32_DEVICE_OK) {
            return false;
        }
    }
    /* Each packed byte carries two pixels, low nibble first. Expand
     * each eight-pixel tile row as a pair of indexed words. */
    uint32_t pair[256];
    for (uint32_t i = 0; i < 256; i++) {
        pair[i] = (i & 15) | ((i >> 4) << 8);
    }
    for (int n = 0; n < GEARS + 16; n++) {
        const uint8_t *src = n < GEARS ? tiles + 512 * n : gears + 512 * (n - GEARS);
        uint32_t bank = n >= NORTH_BELT && n <= WEST_BELT ? 0x50505050u : 0x40404040u;
        for (int y = 0; y < SIDE; y++) {
            uint32_t *dst = bytes + ((n / COLUMNS * SIDE + y) * PITCH + n % COLUMNS * SIDE) / 4;
            const uint8_t *row = src + y / 8 * 128 + y % 8 * 4;
            for (int x = 0; x < 4; x++) {
                const uint8_t *tile = row + x * 32;
                dst[2 * x] = bank | pair[tile[0]] | (pair[tile[1]] << 16);
                dst[2 * x + 1] = bank | pair[tile[2]] | (pair[tile[3]] << 16);
            }
        }
    }
    memset(objects, 0, sizeof(objects));
    memset(last, 0, sizeof(last));
    return gfx_bitmap_alloc(PITCH, SIDE * 5, &atlas) == CONS32_DEVICE_OK &&
           gfx_bitmap_upload(atlas, (const uint8_t *)bytes, sizeof(bytes), PITCH) ==
               CONS32_DEVICE_OK;
}

void rm_tiles_set(const uint8_t *board)
{
    memcpy(floor_cells, board, sizeof(floor_cells));
    refresh = true;
}

void rm_tiles_restore(void)
{
    refresh = true;
}

void rm_tiles_sprite(int slot, int x, int y, int tile)
{
    objects[slot].x = x - 16;
    objects[slot].y = y - 16;
    objects[slot].art = tile / 16;
}

static bool tile(int x, int y, int art, bool keyed)
{
    Cons32GfxBlit b = {atlas,
                       CONS32_GFX_RASTER,
                       art % COLUMNS * SIDE,
                       art / COLUMNS * SIDE,
                       BAY_X + x,
                       BAY_Y + y,
                       SIDE,
                       SIDE,
                       64};
    return (keyed ? gfx_blit_key(&b) : gfx_blit(&b)) == CONS32_DEVICE_OK;
}

static bool touches(int x, int y, Piece *p)
{
    return p->art && p->x < x + SIDE && x < p->x + SIDE && p->y < y + SIDE && y < p->y + SIDE;
}

bool rm_tiles_present(uint32_t phase)
{
    /* Restore just the cells under the previous sprites and any moving gears. */
    for (int i = 0; i < FLOOR_CELLS; i++) {
        int x = i % FLOOR_W * SIDE;
        int y = i / FLOOR_W * SIDE;
        int art = floor_cells[i];
        if (refresh || touches(x, y, last) || touches(x, y, last + 1) ||
            (art == GEAR && phase != last_phase)) {
            if (!tile(x, y, art == GEAR ? GEARS + phase % 16 : art, false)) {
                return false;
            }
        }
    }
    for (int i = 1; i >= 0; i--) {
        Piece *p = &objects[i];
        if (p->art && !tile(p->x, p->y, p->art, true)) {
            return false;
        }
    }
    memcpy(last, objects, sizeof(last));
    last_phase = phase;
    refresh = false;
    return gfx_present(NULL) == CONS32_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
