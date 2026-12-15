/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "raster.h"
#include "scoreboard.h"
#include "tiles.h"

#include <cons32_draw.h>
#include <cons32_pp.h>
#include <cons32_text.h>
#include <string.h>

enum { SLOTS = 128, LABELS = 7, HALF = 32768 };
/* TILE.AFF and SPR.AFF uniform numbers, pixel-processor-v1. */
enum {
    U_LAYER = 17, U_PA, U_PB, U_PC, U_PD, U_REF_X, U_REF_Y,
    U_POSITION, U_PIVOT, U_SIZE, U_FLAGS
};

bool arena_raster;
static CoreContext ctx;
static CoreFrame frame;
static CoreView screen, rink;
static CoreBinding floor_layer, sprites, puck;
static TextRun labels[LABELS];
static Cons32GfxSprite objects[SLOTS];
static uint32_t used, label_count;

bool raster_open(void)
{
    CoreRect view = {0, VIEW_Y, VIEW_W * 2, VIEW_H * 2};
    TextFont font;
    if (core_open(CORE_640, 0, &ctx)) {
        return false;
    }
    if (core_backbuffer(ctx, CORE_RASTER_BACK, &screen) || core_subview(ctx, screen, view, &rink) ||
        text_open(ctx, NULL, LABELS, &font)) {
        core_close(ctx);
        return false;
    }
    for (int i = 0; i < LABELS; i++) {
        if (text_reserve(font, 72, &labels[i])) {
            core_close(ctx);
            return false;
        }
    }
    return true;
}

bool raster_close(void)
{
    return core_close(ctx) == CONS32_DEVICE_OK;
}

bool raster_begin(void)
{
    label_count = 0;
    used = 0;
    return core_begin(ctx, &frame) == CONS32_DEVICE_OK;
}

Cons32DeviceStatus raster_color(uint32_t index, uint32_t rgb)
{
    return arena_raster ? core_palette(ctx, 0, index, &rgb, 1) : gfx_palette_set(index, rgb);
}

Cons32DeviceStatus raster_fill(int x, int y, int w, int h, uint32_t color)
{
    CoreRect rect = {x, y, w, h};
    return arena_raster ? draw_fill(&frame, screen, rect, color, 0) : gfx_fill(x, y, w, h, color);
}

bool raster_label(int x, int y, const char *text, uint32_t fg, uint32_t bg)
{
    CoreInk ink = {fg, bg, 1, 0};
    if (label_count >= LABELS) {
        return false;
    }
    TextRun run = labels[label_count++];
    return !text_set(run, (const uint8_t *)text, strlen(text)) && !text_draw(&frame, screen, run, x, y, ink);
}

static bool sampler(CoreBinding *binding, CoreView tiles, bool sprite)
{
    PPProgram p;
    CoreProgram program;
    pp_begin(&p);
    if (sprite) {
        pp_emit(&p, pp_spr_aff(0, 0), pp_key(0, 0));
        pp_emit(&p, pp_nop(), pp_out(0));
    } else {
        pp_emit(&p, pp_tile_aff(0, 0, 1), pp_out(0));
    }
    if (pp_end(&p) || core_program(ctx, CORE_PP_V1, p.words, p.pairs, &program)) {
        return false;
    }
    /* Only the puck rotates. Keep a separate binding so all other sprites
     * can reuse the fixed scale without updating the matrix each draw. */
    if (sprite && (core_bind(ctx, program, &puck) || core_bind_surface(ctx, puck, 0, tiles))) {
        return false;
    }
    return !core_bind(ctx, program, binding) && !core_bind_surface(ctx, *binding, 0, tiles) &&
           !core_bind_uniform(ctx, *binding, U_PA, HALF) && !core_bind_uniform(ctx, *binding, U_PD, HALF);
}

/* Keep the original 4-bit tiles in VRAM. Both samplers step half a texel per
 * pixel, including the flipped skater poses and the rotating puck. */
bool raster_tiles(const uint8_t *tiles, const uint8_t *poses, uint32_t bytes, const uint16_t *map)
{
    enum { MAP_STRIDE = 64 * 2, MAP_ROWS = 32, MAP_BYTES = MAP_STRIDE * MAP_ROWS };
    CoreResource art, cells;
    CoreView atlas, grid;
    uint32_t start = SKATER * 32;
    CoreSurface sheet = {0, 64, (start + bytes) / 32, 32, 4, CORE_INPUT, CORE_MANAGED, 0};
    CoreSurface floor = {0, MAP_STRIDE, MAP_ROWS, MAP_STRIDE, 8, CORE_MAP, CORE_MANAGED, 0};
    uint32_t layer = CONS32_BG_CTRL(1, 0, 1, 0, 0, 1, 0);
    return !core_alloc(ctx, CORE_VRAM, start + bytes, 0, &art) &&
           !core_upload(ctx, art, 0, tiles, start, NULL) &&
           !core_upload(ctx, art, start, poses, bytes, NULL) && !core_view(ctx, art, &sheet, &atlas) &&
           !core_alloc(ctx, CORE_VRAM, MAP_BYTES, 0, &cells) &&
           !core_upload(ctx, cells, 0, (const uint8_t *)map, MAP_BYTES, NULL) &&
           !core_view(ctx, cells, &floor, &grid) && sampler(&floor_layer, atlas, false) &&
           !core_bind_surface(ctx, floor_layer, 1, grid) && !core_bind_uniform(ctx, floor_layer, U_LAYER, layer) &&
           sampler(&sprites, atlas, true);
}

bool raster_scroll(int x, int y)
{
    CoreRect area = {0, 0, VIEW_W * 2, VIEW_H * 2};
    return !core_begin_bands(&frame, rink, 0) &&
           !core_bind_uniform(ctx, floor_layer, U_REF_X, x * 65536) &&
           !core_bind_uniform(ctx, floor_layer, U_REF_Y, y * 65536) && !core_draw(&frame, floor_layer, area);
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

static bool draw(const Cons32GfxSprite *s)
{
    int x = s->x * 2, y = s->y * 2;
    CoreRect area = {x - s->pivot_x * 2, y - s->pivot_y * 2, s->width * 16, s->height * 16};
    bool spin = s->flags & CONS32_GFX_SPRITE_AFFINE;
    if (spin) {
        area.x = x + s->box.x * 2;
        area.y = y + s->box.y * 2;
        area.w = s->box.width * 2;
        area.h = s->box.height * 2;
    }
    if (area.x >= VIEW_W * 2 || area.y >= VIEW_H * 2 || area.x + area.w <= 0 || area.y + area.h <= 0) {
        return true;
    }
    if (spin && (core_bind_uniform(ctx, puck, U_PA, s->matrix.pa / 2) ||
                 core_bind_uniform(ctx, puck, U_PB, s->matrix.pb / 2) ||
                 core_bind_uniform(ctx, puck, U_PC, s->matrix.pc / 2) ||
                 core_bind_uniform(ctx, puck, U_PD, s->matrix.pd / 2))) {
        return false;
    }
    CoreBinding binding = spin ? puck : sprites;
    uint32_t shape = CONS32_SPRITE_SIZE(s->tile, s->width, s->height);
    uint32_t flags = s->flags | ((s->bank ? s->bank + 4 : 0) << 8);
    return !core_bind_uniform(ctx, binding, U_POSITION, CONS32_PACK_XY(x, y)) &&
           !core_bind_uniform(ctx, binding, U_PIVOT, CONS32_PACK_XY(s->pivot_x, s->pivot_y)) &&
           !core_bind_uniform(ctx, binding, U_SIZE, shape) &&
           !core_bind_uniform(ctx, binding, U_FLAGS, flags) && !core_draw(&frame, binding, area);
}

bool raster_show(void)
{
    /* Lower priority numbers and then lower slots are nearest the viewer. */
    for (int priority = 2; priority >= 0; priority--) {
        for (int i = (int)used - 1; i >= 0; i--) {
            if (objects[i].flags && objects[i].priority == (uint32_t)priority && !draw(&objects[i])) {
                return false;
            }
        }
    }
    CoreFence fence;
    return !core_end_bands(&frame) && !core_submit(&frame, &fence) &&
           !core_wait(ctx, fence, CORE_STARTED, 1000);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
