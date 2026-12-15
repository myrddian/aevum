/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "raster.h"

#include <cons32_gfx.h>
#include <cons32_gfx2.h>

bool soccer_pitch_flips_hud;
bool soccer_pitch_raster;
static uint32_t bitmap;

static bool raster_blit(const SoccerBlit *item, bool keyed)
{
    Cons32GfxBlit blit = {bitmap, CONS32_GFX_RASTER, item->source_x, item->source_y,
                          item->x, item->y, item->width, item->height, 0};
    return (keyed ? gfx_blit_key(&blit) : gfx_blit(&blit)) == CONS32_DEVICE_OK;
}

static bool raster_setup(void)
{
    static uint8_t pixels[ATLAS_BYTES];
    if (soccer_pitch_raster) {
        return true;
    }
    for (uint32_t i = 0; i < 16; i++) {
        if (gfx_palette_set(i, soccer_palette[i]) != CONS32_DEVICE_OK) {
            return false;
        }
    }
    unpack_pitch(pixels);
    if (gfx_bitmap_alloc(SCENE_WIDTH, ATLAS_HEIGHT, &bitmap) != CONS32_DEVICE_OK ||
        gfx_bitmap_upload(bitmap, pixels, sizeof(pixels), SCENE_WIDTH) != CONS32_DEVICE_OK) {
        return false;
    }
    soccer_pitch_raster = true;
    return true;
}

static bool load_pitch(void)
{
    for (uint32_t i = 0; i < 16; i++) {
        if (gfx_scene_palette_set(i, soccer_palette[i]) != CONS32_DEVICE_OK) {
            return false;
        }
    }
    for (uint32_t offset = 0; offset < sizeof(soccer_tiles); offset += 512u) {
        uint32_t remaining = sizeof(soccer_tiles) - offset;
        uint32_t size = remaining < 512u ? remaining : 512u;
        if (gfx_tile_upload(offset / 32u, soccer_tiles + offset, size) != CONS32_DEVICE_OK) {
            return false;
        }
    }
    for (uint32_t y = 0; y < SOCCER_MAP_HEIGHT; y++) {
        if (gfx_map_upload(0, y * 64u, soccer_tilemap + y * SOCCER_MAP_WIDTH,
                           SOCCER_MAP_WIDTH * sizeof(uint16_t)) != CONS32_DEVICE_OK) {
            return false;
        }
    }
    return true;
}

bool soccer_pitch_setup(void)
{
    Cons32GfxBackground pitch = {0}, disabled = {0};
#ifndef SOCCER_LEGACY
    Cons32GfxCaps caps;
    if (gfx_caps(&caps) != CONS32_DEVICE_OK) {
        return false;
    }
    soccer_pitch_flips_hud = caps.driver == CONS32_GFX_DRIVER_V2;
    if (soccer_pitch_flips_hud && (*CONS32_GFX2_STATUS & CONS32_GFX2_INLINE_CP)) {
        return raster_setup();
    }
#endif
    pitch.control = 23;
    return gfx_scene_size(SCENE_WIDTH, SCENE_HEIGHT, 0) == CONS32_DEVICE_OK &&
           gfx_sprites_disable(0, 128) == CONS32_DEVICE_OK && load_pitch() &&
           gfx_scene_background(0, &pitch) == CONS32_DEVICE_OK &&
           gfx_scene_background(1, &disabled) == CONS32_DEVICE_OK && soccer_pitch_show();
}

bool soccer_pitch_show(void)
{
    if (soccer_pitch_raster) {
        return raster_pitch();
    }
    Cons32GfxComposition composition = {
        1, SCENE_X, SCENE_Y, {SCENE_X, SCENE_Y, SCENE_WIDTH, SCENE_HEIGHT}, SOCCER_VIEW_PITCH_KEY};
    return gfx_scene_compose(&composition) == CONS32_DEVICE_OK &&
           gfx_fill(SCENE_X, SCENE_Y, SCENE_WIDTH, SCENE_HEIGHT, SOCCER_VIEW_PITCH_KEY) ==
               CONS32_DEVICE_OK;
}

static bool sprite(uint32_t slot, int32_t x, int32_t y, uint32_t tile, uint32_t size)
{
    if (soccer_pitch_raster) {
        return stage_raster_player(slot, x, y, tile, size);
    }
    Cons32GfxSprite item = {0};
    item.x = x;
    item.y = y;
    item.pivot_x = (int32_t)(4 * size);
    item.pivot_y = item.pivot_x;
    item.tile = tile;
    item.width = size;
    item.height = size;
    item.flags = CONS32_GFX_SPRITE_ENABLE;
    return gfx_scene_sprite(slot, &item) == CONS32_DEVICE_OK;
}

bool soccer_pitch_draw(const SoccerMatch *match, bool hud)
{
    uint32_t fence;
    if (soccer_pitch_raster) {
        return raster_match(match);
    }
    if (!stage_players(match)) {
        return false;
    }
    if (soccer_pitch_flips_hud) {
        return gfx_scene_submit_next(hud ? CONS32_GFX_FLIP : 0, &fence) == CONS32_DEVICE_OK &&
               gfx_frame_wait(fence, CONS32_GFX_FRAME_STARTED, 1000) == CONS32_DEVICE_OK;
    }
    return gfx_scene_submit(&fence) == CONS32_DEVICE_OK &&
           gfx_scene_wait(fence) == CONS32_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
