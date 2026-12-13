/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CREATE_WORLD_H
#define CREATE_WORLD_H
#include "../music/score.h"
#include <stddef.h>

#define WORLD_MAGIC 0x31444c57u
#define MAP_W 20
#define MAP_H 15
#define TILES 16
#define BANKS 4

typedef struct {
    uint32_t side, frames;
    uint8_t duration[8];
    uint8_t pixels[8][1024];
} Art;

typedef struct {
    uint32_t magic;
    uint8_t map[MAP_H][MAP_W];
    uint8_t tiles[TILES][64];
    Art art[BANKS];
    Score song;
} World;

static bool indices(const uint8_t *p, int size)
{
    for (int i = 0; i < size; i++) {
        if (p[i] > 15) {
            return false;
        }
    }
    return true;
}

/* One packed 8x8 PP tile covers 2x2 game pixels at 4x scale. */
static bool fits(const World *w, int replace, const Art *art)
{
    uint32_t n = TILES * 16;
    for (int i = 0; i < BANKS; i++) {
        const Art *a = i == replace ? art : &w->art[i];
        n += a->frames * a->side * a->side / 4;
    }
    return n <= 4096;
}

static bool world_load(World *w, const char *path)
{
    if (FileRead(path, (uint8_t *)w, sizeof *w) != sizeof *w || w->magic != WORLD_MAGIC ||
        !indices((const uint8_t *)w->map, sizeof w->map) ||
        !indices((const uint8_t *)w->tiles, sizeof w->tiles) ||
        (w->song.magic && !score_valid(&w->song))) {
        return false;
    }
    for (int i = 0; i < BANKS; i++) {
        const Art *a = &w->art[i];
        if (a->frames > 8 || (a->side != 8 && a->side != 16 && a->side != 32)) {
            return false;
        }
        for (uint32_t f = 0; f < a->frames; f++) {
            if (!a->duration[f] || a->duration[f] > 20 ||
                !indices(a->pixels[f], a->side * a->side)) {
                return false;
            }
        }
    }
    return fits(w, -1, NULL);
}

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
