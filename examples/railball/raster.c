/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "raster.h"
#include "scoreboard.h"
#include "tiles.h"

#include <stdlib.h>

/* The rink and small object sheet stay in VRAM. Each runner slot holds only
 * its current pose. These use 566,784 bytes of the 1 MiB bitmap heap.
 * Colour zero is transparent on objects. Keep HUD indices 32 to 40 free. */
enum { WIDTH = ARENA_W * 2, HEIGHT = ARENA_H * 2, SHEET_W = 24 * 24, SHEET_H = 64 + 24 };
enum { SLOTS = 128, RUNNER_SIZE = 64, TRAIL = SKATER };
bool arena_raster;
static uint32_t rink, sheet, pose[RUNNERS], last_pose[RUNNERS];
static Cons32GfxSprite objects[SLOTS];
static uint32_t used;
static uint32_t pairs[5][2][256];

static uint32_t colour(uint32_t bank, uint32_t pixel)
{
    return bank && pixel ? 64 + 16 * bank + pixel : pixel;
}

/* One packed pair becomes a four-pixel word and two equal scanlines. */
static void build_pairs(void)
{
    for (int bank = 0; bank < 5; bank++) {
        for (int pair = 0; pair < 256; pair++) {
            uint32_t a = colour(bank, pair & 15) * 257;
            uint32_t b = colour(bank, pair >> 4) * 257;
            pairs[bank][0][pair] = a | b << 16;
            pairs[bank][1][pair] = b | a << 16;
        }
    }
}

static void expand_tile(uint32_t *out, uint32_t stride, uint32_t index, uint32_t bank, uint32_t flip)
{
    const uint8_t *tile = arena_tile(index);
    const uint32_t *table = pairs[bank][flip & 1];
    int reverse = (flip & 1) ? 3 : 0;
    for (int y = 0; y < 8; y++) {
        const uint8_t *row = tile + 4 * ((flip & 2) ? 7 - y : y);
        uint32_t *next = out + stride;
        out[0] = next[0] = table[row[reverse]];
        out[1] = next[1] = table[row[reverse ^ 1]];
        out[2] = next[2] = table[row[reverse ^ 2]];
        out[3] = next[3] = table[row[reverse ^ 3]];
        out += 2 * stride;
    }
}

static void spin(uint32_t *out, int angle)
{
    const uint8_t *tile = arena_tile(PUCK);
    int c = gfx_cos(angle);
    int s = gfx_sin(angle);
    for (int y = -6; y < 6; y++) {
        uint16_t *row = (uint16_t *)out;
        for (int x = -6; x < 6; x++) {
            int u = 4 + ((c * x + s * y) >> 16);
            int v = 4 + ((c * y - s * x) >> 16);
            if (u >= 0 && u < 8 && v >= 0 && v < 8) {
                int pixel = (tile[v * 4 + u / 2] >> ((u & 1) * 4)) & 15;
                row[x + 6] = row[SHEET_W / 2 + x + 6] = colour(3, pixel) * 257;
            }
        }
        out += SHEET_W / 2;
    }
}

static bool sheet_upload(uint32_t *art)
{
    for (uint32_t flip = 0; flip < 4; flip++) {
        uint32_t *dest = art + flip * 16 * (SHEET_W / 4);
        for (uint32_t tile = 0; tile < SKATER; tile++) {
            expand_tile(dest + tile * 4, SHEET_W / 4, tile, tile < PUCK ? 0 : 4, flip);
        }
        expand_tile(dest + TRAIL * 4, SHEET_W / 4, SPARK, 3, flip);
    }
    for (int i = 0; i < 24; i++) {
        spin(art + 64 * (SHEET_W / 4) + i * 6, i * 65536 / 24);
    }
    return gfx_bitmap_alloc(SHEET_W, SHEET_H, &sheet) == CONS32_DEVICE_OK &&
           gfx_bitmap_upload(sheet, (const uint8_t *)art, SHEET_W * SHEET_H, SHEET_W) == CONS32_DEVICE_OK;
}

static bool build_rink(uint32_t *floor, uint32_t *art)
{
    build_pairs();
    if (!sheet_upload(art)) {
        return false;
    }
    for (int ty = 0; ty < ARENA_H / 8; ty++) {
        for (int tx = 0; tx < ARENA_W / 8; tx++) {
            uint32_t entry = arena_map_entry(tx, ty);
            const uint32_t *src = art + (entry & 1023) * 4 + (entry >> 10 & 3) * 16 * (SHEET_W / 4);
            uint32_t *dest = floor + ty * 16 * (WIDTH / 4) + tx * 4;
            for (int y = 0; y < 16; y++) {
                dest[0] = src[0];
                dest[1] = src[1];
                dest[2] = src[2];
                dest[3] = src[3];
                dest += WIDTH / 4;
                src += SHEET_W / 4;
            }
        }
    }
    for (int i = 0; i < RUNNERS; i++) {
        if (gfx_bitmap_alloc(RUNNER_SIZE, RUNNER_SIZE, &pose[i]) != CONS32_DEVICE_OK) {
            return false;
        }
    }
    return gfx_bitmap_alloc(WIDTH, HEIGHT, &rink) == CONS32_DEVICE_OK &&
           gfx_bitmap_upload(rink, (const uint8_t *)floor, WIDTH * HEIGHT, WIDTH) == CONS32_DEVICE_OK;
}

bool raster_open(void)
{
    uint32_t *floor = malloc(WIDTH * HEIGHT);
    uint32_t *art = calloc(SHEET_W, SHEET_H);
    bool ok = floor && art && build_rink(floor, art);
    free(art);
    free(floor);
    return ok;
}

bool raster_scroll(int x, int y)
{
    const Cons32GfxBlit copy = {rink, 0, 2 * x, 2 * y, 0, VIEW_Y, VIEW_W * 2, VIEW_H * 2, 0};
    used = 0;
    return gfx_blit(&copy) == CONS32_DEVICE_OK;
}

bool arena_sprite(uint32_t slot, const Cons32GfxSprite *sprite)
{
    if (!arena_raster) {
        return gfx_scene_sprite(slot, sprite) == CONS32_DEVICE_OK;
    }
    if (slot >= SLOTS) {
        return false;
    }
    objects[slot] = *sprite;
    if (used <= slot) {
        used = slot + 1;
    }
    return true;
}

bool arena_disable(uint32_t slot, uint32_t count)
{
    if (!arena_raster) {
        return gfx_sprites_disable(slot, count) == CONS32_DEVICE_OK;
    }
    if (slot > SLOTS || count > SLOTS - slot) {
        return false;
    }
    for (uint32_t i = 0; i < count; i++) {
        objects[slot + i].flags = 0;
    }
    return true;
}

static bool cache_pose(uint32_t slot, const Cons32GfxSprite *sprite, uint32_t flip)
{
    static uint32_t pixels[RUNNER_SIZE * RUNNER_SIZE / 4];
    uint32_t key = sprite->tile | (sprite->bank << 16) | (flip << 20);
    if (last_pose[slot] == key) {
        return true;
    }
    for (uint32_t y = 0; y < sprite->height; y++) {
        uint32_t *line = pixels + y * 16 * (RUNNER_SIZE / 4);
        for (uint32_t x = 0; x < sprite->width; x++) {
            uint32_t tx = (flip & 1) ? sprite->width - 1 - x : x;
            expand_tile(line + x * 4, RUNNER_SIZE / 4, sprite->tile + y * sprite->width + tx,
                        sprite->bank, flip);
        }
    }
    last_pose[slot] = key;
    return gfx_bitmap_upload(pose[slot], (const uint8_t *)pixels, sizeof(pixels), RUNNER_SIZE) == CONS32_DEVICE_OK;
}

static bool draw(uint32_t index, uint32_t tick)
{
    const Cons32GfxSprite *s = &objects[index];
    uint32_t flip = (s->flags >> 2) & 3;
    Cons32GfxBlit cmd = {sheet, 0, 0, 0, (s->x - s->pivot_x) * 2,
                         VIEW_Y + (s->y - s->pivot_y) * 2, s->width * 16, s->height * 16, 0};
    if (cmd.destination_x >= VIEW_W * 2 || cmd.destination_y >= VIEW_Y + VIEW_H * 2 ||
        cmd.destination_x + (int)cmd.width <= 0 || cmd.destination_y + (int)cmd.height <= VIEW_Y) {
        return true;
    }
    if (index < RUNNERS) {
        if (!cache_pose(index, s, flip)) {
            return false;
        }
        cmd.source = pose[index];
    } else if (s->tile == PUCK) {
        cmd.source_x = (s->matrix.pa == 65536 ? 0 : tick % 24) * 24;
        cmd.source_y = 64;
        cmd.destination_x -= 4;
        cmd.destination_y -= 4;
        cmd.width = cmd.height = 24;
    } else {
        cmd.source_x = (s->tile == SPARK && s->bank == 3 ? TRAIL : s->tile) * 16;
        cmd.source_y = flip * 16;
    }
    return gfx_blit_key(&cmd) == CONS32_DEVICE_OK;
}

bool raster_show(uint32_t tick)
{
    if (gfx_clip(0, VIEW_Y, VIEW_W * 2, VIEW_H * 2) != CONS32_DEVICE_OK) {
        return false;
    }
    /* Lower priority numbers and then lower slots are nearest the viewer. */
    for (int priority = 2; priority >= 0; priority--) {
        for (int i = (int)used - 1; i >= 0; i--) {
            if (objects[i].flags && objects[i].priority == (uint32_t)priority && !draw(i, tick)) {
                return false;
            }
        }
    }
    return gfx_clip(0, 0, 640, 480) == CONS32_DEVICE_OK && gfx_present(0) == CONS32_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
