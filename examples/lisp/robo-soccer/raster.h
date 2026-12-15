/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef DEMO_ROBO_SOCCER_RASTER_H
#define DEMO_ROBO_SOCCER_RASTER_H

#include "pitch.h"

/* Compact V2 shares one palette. The art uses 0..15, the HUD starts at INK (32).
 * Unpack the original tiles once. Keep the five objects' source rectangles below
 * the field so each animation frame needs only one copy and five keyed blits. */
#define ATLAS_HEIGHT (SCENE_HEIGHT + 32u)
#define ATLAS_BYTES (SCENE_WIDTH * ATLAS_HEIGHT)

typedef struct {
    int32_t source_x, source_y, x, y;
    uint32_t width, height;
} SoccerBlit;

static SoccerBlit players[5];

static void unpack_tile(uint8_t *out, uint32_t tile)
{
    const uint8_t *src = soccer_tiles + tile * 32;
    for (uint32_t y = 0; y < 8; y++) {
        uint8_t *row = out + y * SCENE_WIDTH;
        for (uint32_t x = 0; x < 8; x += 2) {
            uint32_t pair = *src++;
            row[x] = pair & 15u;
            row[x + 1] = pair >> 4;
        }
    }
}

static uint32_t art_x(uint32_t tile)
{
    return tile == SOCCER_ART_MINT ? 0 : tile == SOCCER_ART_CORAL ? 32 :
           tile == SOCCER_ART_BALL ? 64 : 80;
}

static void unpack_player(uint8_t *out, uint32_t tile, uint32_t size)
{
    uint32_t left = art_x(tile);
    for (uint32_t y = 0; y < size; y++) {
        uint8_t *row = out + (SCENE_HEIGHT + y * 8) * SCENE_WIDTH + left;
        for (uint32_t x = 0; x < size; x++) {
            unpack_tile(row + x * 8, tile++);
        }
    }
}

static void unpack_pitch(uint8_t *out)
{
    for (uint32_t y = 0; y < SOCCER_MAP_HEIGHT; y++) {
        for (uint32_t x = 0; x < SOCCER_MAP_WIDTH; x++) {
            unpack_tile(out + y * 8 * SCENE_WIDTH + x * 8, soccer_tilemap[y * SOCCER_MAP_WIDTH + x]);
        }
    }
    unpack_player(out, SOCCER_ART_MINT, 4);
    unpack_player(out, SOCCER_ART_CORAL, 4);
    unpack_player(out, SOCCER_ART_BALL, 2);
    unpack_player(out, SOCCER_ART_NOSE, 1);
}

static bool stage_raster_player(uint32_t slot, int32_t x, int32_t y, uint32_t tile, uint32_t size)
{
    int32_t pivot = (int32_t)(4 * size);
    SoccerBlit player = {(int32_t)art_x(tile), SCENE_HEIGHT, SCENE_X + x - pivot,
                         SCENE_Y + y - pivot, 8 * size, 8 * size};
    players[slot] = player;
    return true;
}

static bool raster_blit(const SoccerBlit *item, bool keyed);

static bool raster_pitch(void)
{
    static const SoccerBlit pitch = {0, 0, SCENE_X, SCENE_Y, SCENE_WIDTH, SCENE_HEIGHT};
    return raster_blit(&pitch, false);
}

static bool raster_match(const SoccerMatch *match)
{
    if (!stage_players(match) || !raster_pitch()) {
        return false;
    }
    /* Lower sprite slots have priority. Draw the ball and noses last. */
    for (uint32_t slot = 5; slot > 0; slot--) {
        if (!raster_blit(&players[slot - 1], true)) {
            return false;
        }
    }
    return soccer_view_present();
}

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
