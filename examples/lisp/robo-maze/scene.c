/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "raster.h"
#include "tiles.h"
#include "factory-art.h"
#include "view.h"
#include <aevum.h>
#include <aevum_gfx.h>
#include <kernel.h>
#include <string.h>

/* A decision can move one tile and then ride a belt. Only coordinates
 * and the sprite index survive the call into Lisp, never a board pointer. */
static struct {
    int x[8], y[8], art;
    uint32_t next, count, blank;
    bool pipeline, failed;
} motion;

bool rm_scene_open(void)
{
    AevumGfxCaps caps;
    memset(&motion, 0, sizeof(motion));
    if (gfx_caps(&caps) != AEVUM_DEVICE_OK) {
        return false;
    }
    if (rm_compact) {
        return rm_atlas(pixels, rotor_frames, palette);
    }
    motion.pipeline = caps.driver == AEVUM_GFX_DRIVER_V2;
    AevumGfxBackground factory = {0}, off = {0};
    factory.control = 1u | (3u << 1) | (2u << 4) | (1u << 6);
    AevumGfxComposition window = {1, BAY_X, BAY_Y, {BAY_X, BAY_Y, 640, 480}, BAY_KEY};
    for (uint32_t i = 0; i < 16; i++) {
        if (gfx_scene_palette_set(i, palette[i]) != AEVUM_DEVICE_OK ||
            gfx_scene_palette_set(16u + i, palette[i]) != AEVUM_DEVICE_OK) {
            return false;
        }
    }
    for (uint32_t at = 0; at < sizeof(pixels); at += 512u) {
        uint32_t bytes = sizeof(pixels) - at;
        if (gfx_tile_upload(at / 32u, pixels + at, bytes < 512u ? bytes : 512u) !=
            AEVUM_DEVICE_OK) {
            return false;
        }
    }
    return gfx_scene_size(640, 480, 0) == AEVUM_DEVICE_OK &&
           gfx_sprites_disable(0, 128) == AEVUM_DEVICE_OK &&
           gfx_scene_background(0, &factory) == AEVUM_DEVICE_OK &&
           gfx_scene_background(1, &off) == AEVUM_DEVICE_OK &&
           gfx_scene_compose(&window) == AEVUM_DEVICE_OK;
}

static int32_t relay_cell, lift_cell;

bool rm_scene_board(const uint8_t *board)
{
    relay_cell = -1;
    lift_cell = -1;
    if (rm_compact) {
        rm_tiles_set(board);
        for (int i = 0; i < FLOOR_CELLS; i++) {
            if (board[i] == RELAY) {
                relay_cell = i;
            } else if (board[i] == LIFT) {
                lift_cell = i;
            }
        }
        return relay_cell >= 0 && lift_cell >= 0;
    }
    uint32_t aligned[40];
    uint16_t *row = (uint16_t *)aligned;
    for (int y = 0; y < 60; y++) {
        for (int x = 0; x < 80; x++) {
            int cell = (y / 4) * FLOOR_W + x / 4;
            int tile = board[cell];
            row[x] = (uint16_t)(16 * tile + 4 * (y % 4) + x % 4);
            if (tile >= NORTH_BELT && tile <= WEST_BELT) {
                row[x] |= 1u << 12;
            }
            if (tile == RELAY) {
                relay_cell = cell;
            } else if (tile == LIFT) {
                lift_cell = cell;
            }
        }
        if (gfx_map_upload(0, (uint32_t)y * 128u, row, sizeof(aligned)) != AEVUM_DEVICE_OK) {
            return false;
        }
    }
    return relay_cell >= 0 && lift_cell >= 0;
}

static bool sprite(int slot, int x, int y, int tile, int extent)
{
    if (rm_compact) {
        rm_tiles_sprite(slot, x, y, tile);
        return true;
    }
    AevumGfxSprite item = {0};
    item.x = x;
    item.y = y;
    item.pivot_x = extent * 4;
    item.pivot_y = extent * 4;
    item.tile = (uint32_t)tile;
    item.width = (uint32_t)extent;
    item.height = (uint32_t)extent;
    item.flags = AEVUM_GFX_SPRITE_ENABLE;
    return gfx_scene_sprite((uint32_t)slot, &item) == AEVUM_DEVICE_OK;
}

static uint32_t parked_cell, phase_shown;
static int rover_art;

static bool machinery(uint32_t phase)
{
    static const uint32_t glow[] = {
        0x72e7c2, 0x65d6b3, 0x56bfa0, 0x48a78e, 0x40947f, 0x48a78e, 0x56bfa0, 0x65d6b3,
    };
    if (rm_compact) {
        return gfx_palette_set(80 + 7, glow[phase % 8]) == AEVUM_DEVICE_OK;
    }
    return gfx_scene_palette_set(16 + 7, glow[phase % 8]) == AEVUM_DEVICE_OK &&
           gfx_tile_upload(16 * GEAR, rotor_frames + (phase % 16) * 512u, 512) == AEVUM_DEVICE_OK;
}

bool rm_scene_idle(void)
{
    static const int bob[] = {0, -1, -2, -2, -1, 0, 1, 1};
    uint32_t phase = TimeMs() / 140u;
    if (phase == phase_shown) {
        return true;
    }
    phase_shown = phase;
    int art = rover_art + (phase % 24 == 0 ? 16 : 0);
    uint32_t fence;
    return machinery(phase) &&
           sprite(0, (int)(parked_cell % FLOOR_W) * 32 + 16,
                  (int)(parked_cell / FLOOR_W) * 32 + 16 + bob[phase % 8], art, 4) &&
           (rm_compact ? rm_tiles_present(phase) :
            gfx_scene_submit(&fence) == AEVUM_DEVICE_OK && gfx_scene_wait(fence) == AEVUM_DEVICE_OK);
}

static void slide(uint32_t from, uint32_t to)
{
    int x = (int)(from % FLOOR_W) * 32 + 16;
    int y = (int)(from / FLOOR_W) * 32 + 16;
    int dx = (int)(to % FLOOR_W) * 32 + 16 - x;
    int dy = (int)(to / FLOOR_W) * 32 + 16 - y;
    int frames = from == to ? 1 : 4;
    for (int i = 1; i <= frames; i++) {
        motion.x[motion.count] = x + dx * i / frames;
        motion.y[motion.count] = y + dy * i / frames;
        motion.count++;
    }
}

static bool advance(void)
{
    uint32_t fence;
    uint32_t i = motion.next++;
    if (!sprite(0, motion.x[i], motion.y[i], motion.art, 4)) {
        return false;
    }
    if (rm_compact) {
        return rm_tiles_present(phase_shown);
    }
    if (motion.pipeline) {
        uint32_t event = motion.next < motion.count ? AEVUM_GFX_FRAME_STARTED : AEVUM_GFX_FRAME_PUBLISHED;
        return gfx_scene_submit_next(0, &fence) == AEVUM_DEVICE_OK &&
               gfx_frame_wait(fence, event, 1000) == AEVUM_DEVICE_OK;
    }
    return gfx_scene_submit(&fence) == AEVUM_DEVICE_OK &&
           gfx_scene_wait(fence) == AEVUM_DEVICE_OK;
}

/* Let the HUD and the next pilot evaluation run between positions. The
 * last position is published before switching floors or entering an editor. */
void rm_motion_tick(void)
{
    if (!motion.failed && motion.next < motion.count && motion.blank != *AEVUM_VIDEO_FRAME) {
        motion.failed = !advance();
        motion.blank = *AEVUM_VIDEO_FRAME;
    }
}

bool rm_motion_finish(void)
{
    while (!motion.failed && motion.next < motion.count) {
        motion.failed = !advance();
    }
    return !motion.failed;
}

bool rm_scene_draw(const FactoryView *view, uint32_t previous)
{
    static const int step[] = {-FLOOR_W, 1, FLOOR_W, -1};
    motion.next = 0;
    motion.count = 0;
    int goal = view->target == 1 ? relay_cell : lift_cell;
    int art = view->facing == 0 ? 160 : 208 + 32 * ((int)view->facing - 1);
    parked_cell = view->cell;
    rover_art = art;
    uint32_t phase = TimeMs() / 140u;
    if (phase != phase_shown && !machinery(phase)) {
        return false;
    }
    phase_shown = phase;
    if (view->turns % 7 == 4) {
        art += 16;
    }
    if (!sprite(1, goal % FLOOR_W * 32 + 16, goal / FLOOR_W * 32 + 15, 192, 4)) {
        return false;
    }
    if (view->event == 5 || view->event == 7) {
        previous = view->cell;
    } else if (view->event == 3 && previous != view->cell) {
        int delta = step[view->facing];
        int via = (int)previous;
        if (strcmp(view->action, "FORWARD") == 0) {
            via += delta;
        } else if (strcmp(view->action, "BACK") == 0) {
            via -= delta;
        }
        if (via >= 0 && via < FLOOR_CELLS && view->board[via] != WALL &&
            (uint32_t)via != previous && (uint32_t)via != view->cell) {
            slide(previous, (uint32_t)via);
            previous = (uint32_t)via;
        }
    }
    slide(previous, view->cell);
    motion.art = art;
    if (!view->running || !motion.pipeline) {
        return rm_motion_finish();
    }
    motion.blank = *AEVUM_VIDEO_FRAME - 1;
    rm_motion_tick();
    return !motion.failed;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
