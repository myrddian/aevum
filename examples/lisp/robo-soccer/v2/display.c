/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "raster.h"

#include <cons32_copper_blitter.h>
#include <cons32_g2.h>
#include <cons32_gfx2.h>
#include <kernel.h>
#include <string.h>

/* LIBG2 raw mode. Slots 1 and 2 are the raster pages. Slot 3 holds the font,
 * 4..7 the pitch surfaces and 8 the scene target. The two pixel programs
 * start at 32, followed by five sprites and space for the HUD transfers. */
#define XY(x, y) CONS32_PACK_XY(x, y)
#define SCENE_SIZE XY(SCENE_WIDTH, SCENE_HEIGHT)
#define SCENE_LIST 224u
#define SPRITES 34u
#define HUD 40u
#define TRANSFERS (255u - HUD)
#define OK(call) ((call) == CONS32_DEVICE_OK)

/* The serial control build changes only this event. */
#ifndef SOCCER_WAIT_EVENT
#define SOCCER_WAIT_EVENT CONS32_G2_STARTED
#endif

static uint32_t commands[TRANSFERS + 1];
static uint32_t pending;
bool soccer_pitch_flips_hud = true;
bool soccer_pitch_raster;

/* Raster changes precede the pitch. The display code paints a second copy
 * on the other page after a flip. Carry that work into the next commit.
 * The working bank is reusable at STARTED, even while the PP is drawing. */
static bool flush(uint32_t flags)
{
    uint32_t fence;
    commands[pending] = flags & CONS32_G2_RAW_FLIP_SCENE ? 0x01000000u | SCENE_LIST : 0;
    if (!OK(g2_raw_words(0, commands, pending + 1)) || !OK(g2_raw_commit(flags, &fence))) {
        return false;
    }
    pending = 0;
    return OK(g2_frame_wait(fence, SOCCER_WAIT_EVENT, 1000));
}

static bool transfer(uint32_t op, const uint32_t *descriptor)
{
    if (pending == TRANSFERS && !flush(0)) {
        return false;
    }
    uint32_t slot = HUD + pending;
    if (!OK(g2_raw_slot(slot, descriptor))) {
        return false;
    }
    commands[pending++] = op | slot;
    return true;
}

static bool raster_blit(const SoccerBlit *item, bool keyed)
{
    uint32_t copy[16] = {4, 1, XY(item->source_x, item->source_y), XY(item->x, item->y),
                         0, 0, XY(item->width, item->height)};
    return transfer(keyed ? 0x34000000u : 0x33000000u, copy);
}

bool soccer_view_fill(int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t color)
{
    uint32_t fill[16] = {0, 1, 0, XY(x, y), 0, 0, XY(w, h), color};
    return transfer(0x35000000, fill);
}

bool soccer_display_text(int32_t x, int32_t y, const char *text, uint32_t length, uint32_t color)
{
    uint32_t expand[16] = {3, 1, 0, 0, 0, 0, XY(8, 16), color, CONS32_BLIT_TRANSPARENT};
    for (uint32_t i = 0; i < length; i++) {
        expand[2] = XY(0, 16u * (uint8_t)text[i]);
        expand[3] = XY(x + 8 * (int32_t)i, y);
        if (!transfer(0x36000000, expand)) {
            return false;
        }
    }
    return true;
}

bool soccer_view_present(void)
{
    return flush(CONS32_G2_RAW_FLIP_RASTER);
}

bool soccer_display_wait(void)
{
    WaitFrame();
    return true;
}

/* The compact display has only raster pages. Bind the font at slot 3 and
 * the unpacked pitch and player atlas at slot 4, both in the same VRAM asset. */
static bool load_raster_art(void)
{
    static uint8_t art[4096 + ATLAS_BYTES];
    uint32_t handle, done;
    Cons32G2Asset asset;
    uint32_t font[16] = {0, XY(8, 4096), 1, 0x80000000};
    uint32_t atlas[16] = {0, XY(SCENE_WIDTH, ATLAS_HEIGHT), SCENE_WIDTH, 0x80000003};

    unpack_pitch(art + 4096);
    if (!OK(g2_palette_set(CONS32_G2_PALETTE_RASTER, 0, soccer_palette, 16)) ||
        !OK(g2_font_read(0, art, 256)) || !OK(g2_asset_alloc(sizeof(art), 0, &handle)) ||
        !OK(g2_asset_upload(handle, 0, art, sizeof(art), &done)) || done != sizeof(art) ||
        !OK(g2_asset_info(handle, &asset))) {
        return false;
    }
    font[0] = asset.vram;
    atlas[0] = asset.vram + 4096;
    return OK(g2_raw_begin()) && OK(g2_raw_slot(3, font)) && OK(g2_raw_slot(4, atlas));
}

/* Retain the font, tiles and padded map together until the session closes. */
typedef struct {
    uint8_t font[4096];
    uint8_t tiles[sizeof(soccer_tiles)];
    uint16_t map[64 * 32];
} Art;

static bool load_art(void)
{
    static Art art;
    uint32_t handle, done;
    Cons32G2Asset asset;
    uint32_t font[16] = {0, XY(8, 4096), 1, 0x80000000};

    memcpy(art.tiles, soccer_tiles, sizeof(art.tiles));
    for (uint32_t y = 0; y < SOCCER_MAP_HEIGHT; y++) {
        memcpy(&art.map[y * 64], soccer_tilemap + y * SOCCER_MAP_WIDTH, SOCCER_MAP_WIDTH * 2);
    }
    if (!OK(g2_font_read(0, art.font, 256)) || !OK(g2_asset_alloc(sizeof(art), 0, &handle)) ||
        !OK(g2_asset_upload(handle, 0, (const uint8_t *)&art, sizeof(art), &done)) ||
        done != sizeof(art) || !OK(g2_asset_info(handle, &asset))) {
        return false;
    }
    font[0] = asset.vram;
    return OK(g2_raw_begin()) && OK(g2_raw_slot(3, font)) &&
           OK(g2_raw_managed(6, handle, sizeof(art.font), 64, sizeof(art.tiles) / 32, 32,
                             CONS32_G2_INPUT4)) &&
           OK(g2_raw_managed(7, handle, sizeof(art.font) + sizeof(art.tiles), 128, 32, 128,
                             CONS32_G2_MAP8));
}

/* Backdrop index zero lets TILE write every pixel. Sprite texel zero is
 * transparent. Reverse slot order puts the ball and noses above the bodies. */
static bool install_pitch(void)
{
    static const uint32_t scene[16] = {0, SCENE_SIZE, 640, 0x80002003};
    static const uint32_t background[16] = {0x20020000, 0x5C000000}; /* TILE S0,S1 | OUT */
    static const uint32_t player[16] = {0x30000000, 0x40080000, 0, 0x5C000000}; /* SPR | KEY, OUT */
    static const uint32_t list[] = {
        0x10000600, 0x10000701,                         /* S0 tiles, S1 map */
        0x12010011, 0x10,                               /* U17 map width 64, height 32 */
        0x22010008, 92,                                 /* two bands */
        0x11000020, 0x20020000, 0,          SCENE_SIZE, /* pitch */
        0x11000121,                                     /* two-word sprite program */
        0x21000026, 0x21000025, 0x21000024, 0x21000023, 0x21000022, 0x23000000, 0, /* ENDB, END */
    };
    return OK(g2_raw_slot(8, scene)) && OK(g2_raw_slot(32, background)) &&
           OK(g2_raw_slot(33, player)) && OK(g2_raw_words(SCENE_LIST, list, sizeof(list) / 4));
}

bool soccer_display_open(const uint32_t *colors, uint32_t count)
{
    if (!OK(g2_open(CONS32_G2_640, 0))) {
        return false;
    }
    pending = 0;
    soccer_pitch_raster = (*CONS32_GFX2_STATUS & CONS32_GFX2_INLINE_CP) != 0;
    bool ready = OK(g2_palette_set(CONS32_G2_PALETTE_RASTER, INK, colors, count));
    if (ready && soccer_pitch_raster) {
        ready = load_raster_art();
    } else if (ready) {
        ready = OK(g2_palette_set(CONS32_G2_PALETTE_SCENE, 0, soccer_palette, 16)) &&
                load_art() && install_pitch();
    }
    if (!ready) {
        g2_close();
        return false;
    }
    return true;
}

bool soccer_display_reveal(void)
{
    Cons32G2Frame frame;
    return OK(g2_frame_status(&frame)) &&
           OK(g2_frame_wait(frame.issued, CONS32_G2_PUBLISHED, 1000));
}

void soccer_display_close(void)
{
    g2_close();
}

bool soccer_pitch_setup(void)
{
    if (soccer_pitch_raster) {
        return true;
    }
    Cons32G2Present view = {1, XY(SCENE_X, SCENE_Y), XY(SCENE_X, SCENE_Y), SCENE_SIZE,
                            SOCCER_VIEW_PITCH_KEY};
    return OK(g2_present(&view)) && soccer_pitch_show();
}

bool soccer_pitch_show(void)
{
    if (soccer_pitch_raster) {
        return raster_pitch();
    }
    return soccer_view_fill(SCENE_X, SCENE_Y, SCENE_WIDTH, SCENE_HEIGHT, SOCCER_VIEW_PITCH_KEY);
}

static bool sprite(uint32_t slot, int32_t x, int32_t y, uint32_t tile, uint32_t size)
{
    if (soccer_pitch_raster) {
        return stage_raster_player(slot, x, y, tile, size);
    }
    uint32_t player[16] = {XY(x, y), XY(4 * size, 4 * size), CONS32_SPRITE_SIZE(tile, size, size),
                           1};
    return OK(g2_raw_slot(SPRITES + slot, player));
}

bool soccer_pitch_draw(const SoccerMatch *match, bool hud)
{
    if (soccer_pitch_raster) {
        return raster_match(match);
    }
    uint32_t flags = CONS32_G2_RAW_FLIP_SCENE;
    if (hud || pending != 0) {
        flags |= CONS32_G2_RAW_FLIP_RASTER;
    }
    return stage_players(match) && flush(flags);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
