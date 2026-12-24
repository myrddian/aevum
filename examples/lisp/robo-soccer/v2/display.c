/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "raster.h"

#include <aevum_copper_blitter.h>
#include <aevum_g2.h>
#include <aevum_gfx2.h>
#include <kernel.h>
#include <string.h>

/* LIBG2 raw mode. Slots 1 and 2 are the raster pages. Slot 3 holds the font,
 * 4 the pitch and players. The transfers' slots start at 40. */
#define XY(x, y) AEVUM_PACK_XY(x, y)
#define HUD 40u
#define TRANSFERS (255u - HUD)
#define OK(call) ((call) == AEVUM_DEVICE_OK)

/* The serial control build changes only this event. */
#ifndef SOCCER_WAIT_EVENT
#define SOCCER_WAIT_EVENT AEVUM_G2_STARTED
#endif

static uint32_t commands[TRANSFERS + 1];
static uint32_t pending;
bool soccer_pitch_flips_hud = true;
bool soccer_pitch_raster = true;

/* Raster changes precede the pitch. The display code paints a second copy
 * on the other page after a flip. Carry that work into the next commit.
 * The working bank is reusable at STARTED, even while the PP is drawing. */
static bool flush(uint32_t flags)
{
    uint32_t fence;
    commands[pending] = 0;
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
    uint32_t expand[16] = {3, 1, 0, 0, 0, 0, XY(8, 16), color, AEVUM_BLIT_TRANSPARENT};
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
    return flush(AEVUM_G2_RAW_FLIP_RASTER);
}

bool soccer_display_wait(void)
{
    WaitFrame();
    return true;
}

/* V2 has only raster pages. Bind the font at slot 3 and
 * the unpacked pitch and player atlas at slot 4, both in the same VRAM asset. */
static bool load_raster_art(void)
{
    static uint8_t art[4096 + ATLAS_BYTES];
    uint32_t handle, done;
    AevumG2Asset asset;
    uint32_t font[16] = {0, XY(8, 4096), 1, 0x80000000};
    uint32_t atlas[16] = {0, XY(SCENE_WIDTH, ATLAS_HEIGHT), SCENE_WIDTH, 0x80000003};

    unpack_pitch(art + 4096);
    if (!OK(g2_palette_set(AEVUM_G2_PALETTE_RASTER, 0, soccer_palette, 16)) ||
        !OK(g2_font_read(0, art, 256)) || !OK(g2_asset_alloc(sizeof(art), 0, &handle)) ||
        !OK(g2_asset_upload(handle, 0, art, sizeof(art), &done)) || done != sizeof(art) ||
        !OK(g2_asset_info(handle, &asset))) {
        return false;
    }
    font[0] = asset.vram;
    atlas[0] = asset.vram + 4096;
    return OK(g2_raw_begin()) && OK(g2_raw_slot(3, font)) && OK(g2_raw_slot(4, atlas));
}

bool soccer_display_open(const uint32_t *colors, uint32_t count)
{
    if (!OK(g2_open(AEVUM_G2_640, 0))) {
        return false;
    }
    pending = 0;
    if (!OK(g2_palette_set(AEVUM_G2_PALETTE_RASTER, INK, colors, count)) || !load_raster_art()) {
        g2_close();
        return false;
    }
    return true;
}

bool soccer_display_reveal(void)
{
    AevumG2Frame frame;
    return OK(g2_frame_status(&frame)) &&
           OK(g2_frame_wait(frame.issued, AEVUM_G2_PUBLISHED, 1000));
}

void soccer_display_close(void)
{
    g2_close();
}

bool soccer_pitch_setup(void)
{
    return true;
}

bool soccer_pitch_show(void)
{
    return raster_pitch();
}

static bool sprite(uint32_t slot, int32_t x, int32_t y, uint32_t tile, uint32_t size)
{
    return stage_raster_player(slot, x, y, tile, size);
}

bool soccer_pitch_draw(const SoccerMatch *match, bool hud)
{
    (void)hud;
    return raster_match(match);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
