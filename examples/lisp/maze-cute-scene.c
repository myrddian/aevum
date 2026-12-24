/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "maze-cute-scene.h"

#include "../graphics/guest/stage.h"

#include <aevum_draw.h>
#include <aevum_scene2.h>
#include <aevum_text.h>
#include <kernel.h>
#include <string.h>

enum { WIDTH = 272, HEIGHT = 176, TILE_ROWS = 6, TILES = 3 * TILE_ROWS, MAP_ROWS = 22, LABELS = 7 };

#define TRY(call)                                                                                  \
    do {                                                                                           \
        if ((call) != AEVUM_DEVICE_OK) {                                                           \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

typedef struct {
    TextRun run;
    int32_t x, y;
    uint32_t color;
} Label;

static CoreContext ctx;
static CoreView screen, window;
static DemoStage stage;
static SceneId maze;
static Label labels[LABELS];
static uint32_t label_count;
static uint32_t pages; /* Pages that already hold the frame around the maze */

static int32_t hex_digit(uint32_t ch)
{
    if (ch >= '0' && ch <= '9') {
        return (int32_t)(ch - '0');
    }
    if (ch >= 'a' && ch <= 'f') {
        return (int32_t)(ch - 'a' + 10u);
    }
    return -1;
}

static uint32_t unpack(LispWorld *world, LispValue value, uint8_t *out, uint32_t capacity)
{
    const LispValue *text = lisp_object(world, value, LISP_STRING);
    if (text == NULL || text[0] > 2 * capacity || (text[0] & 1u) != 0) {
        return 0;
    }
    uint32_t length = text[0] / 2u;
    for (uint32_t i = 0; i < length; i++) {
        int32_t high = hex_digit(text[1u + 2u * i]);
        int32_t low = hex_digit(text[2u + 2u * i]);
        if (high < 0 || low < 0) {
            return 0;
        }
        out[i] = (uint8_t)(16 * high + low);
    }
    return length;
}

static bool load_palette(const LispValue *palette)
{
    static const uint32_t hud[] = {0x090f1e, 0, 0x21364a, 0, 0x9db6c9, 0xe1eef3, 0x56e8c6};
    uint32_t colors[16];
    for (uint32_t i = 0; i < 16; i++) {
        colors[i] = (uint32_t)lisp_number(palette[i + 1u]);
        if ((palette[i + 1u] & 3u) != 0 || colors[i] > 0xffffffu) {
            return false;
        }
    }
    TRY(core_palette(ctx, 0, 0, colors, 16));
    TRY(core_palette(ctx, 0, 16, hud, 7));
    return true;
}

static bool load_scene(LispWorld *world, const LispValue *tiles, const LispValue *rows)
{
    static uint32_t art[8 * TILES];
    static uint16_t cells[64 * 32];
    SceneConfig config = {0};
    CoreResource memory;
    for (uint32_t i = 0; i < TILE_ROWS; i++) {
        if (unpack(world, tiles[i + 1u], (uint8_t *)(art + 24u * i), 96) == 0) {
            return false;
        }
    }
    for (uint32_t i = 0; i < MAP_ROWS; i++) {
        if (unpack(world, rows[i + 1u], (uint8_t *)(cells + 64u * i), 68) != 68u) {
            return false;
        }
    }
    config.tile_count = TILES;
    config.layer_count = 1;
    config.sprite_count = CUTE_SPRITES;
    config.layers[0].width = 64;
    config.layers[0].height = 32;
    config.layers[0].flags = AEVUM_SCENE_OPAQUE;
    TRY(stage_upload(ctx, art, sizeof(art), &memory));
    TRY(stage_tiles(ctx, memory, 0, TILES, &config.tiles));
    TRY(stage_map(ctx, cells, 64, 32, &config.layers[0].cells));
    TRY(scene_attach(ctx, &config, &maze));
    return true;
}

static bool label(TextFont font, int32_t x, int32_t y, const char *text, uint32_t color)
{
    Label *next = &labels[label_count++];
    uint32_t length = (uint32_t)strlen(text);
    next->x = x;
    next->y = y;
    next->color = color;
    TRY(text_reserve(font, length, &next->run));
    TRY(text_set(next->run, (const uint8_t *)text, length));
    return true;
}

static bool load_labels(uint32_t generation, uint32_t solved)
{
    char footer[] = "GEN 0    SOLVED 0/8";
    TextFont font;
    footer[4] = (char)('0' + generation);
    footer[16] = (char)('0' + solved);
    label_count = 0;
    TRY(text_open(ctx, NULL, LABELS, &font));
    return label(font, 48, 17, "STAR SEEKER", 21) &&
           label(font, 48, 39, "SPACE PLAY/PAUSE   R RESTART   Q QUIT", 20) &&
           label(font, 372, 17, "READY", 20) && label(font, 440, 17, "PLAYING", 20) &&
           label(font, 526, 17, "PAUSED", 20) && label(font, 48, 442, footer, 22) &&
           label(font, 440, 442, "STAR FOUND!", 64);
}

static bool fill(CoreFrame *frame, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color)
{
    CoreRect area = {x, y, w, h};
    return draw_fill(frame, screen, area, color, 0) == AEVUM_DEVICE_OK;
}

static bool hud(CoreFrame *frame)
{
    if (!fill(frame, 0, 0, 640, 480, 16) || !fill(frame, 43, 63, 554, 362, 18) ||
        !fill(frame, 372, 35, 40, 2, 61) || !fill(frame, 440, 35, 56, 2, 62) ||
        !fill(frame, 526, 35, 48, 2, 63)) {
        return false;
    }
    for (uint32_t i = 0; i < label_count; i++) {
        CoreInk ink = {labels[i].color, 0, 0, 0};
        TRY(text_draw(frame, screen, labels[i].run, labels[i].x, labels[i].y, ink));
    }
    return true;
}

bool maze_cute_setup(LispWorld *world, LispValue assets, uint32_t generation, uint32_t solved)
{
    const LispValue *bundle = lisp_object(world, assets, LISP_VECTOR);
    if (bundle == NULL || bundle[0] != 3) {
        return false;
    }
    const LispValue *palette = lisp_object(world, bundle[1], LISP_VECTOR);
    const LispValue *tiles = lisp_object(world, bundle[2], LISP_VECTOR);
    const LispValue *rows = lisp_object(world, bundle[3], LISP_VECTOR);
    if (palette == NULL || palette[0] != 16 || tiles == NULL || tiles[0] != TILE_ROWS ||
        rows == NULL || rows[0] != MAP_ROWS || GraphicsOwned()) {
        return false;
    }
    if (core_open(CORE_640, 0, &ctx) != AEVUM_DEVICE_OK) {
        ctx = 0;
        /* A failed open can leave the screen lent to this task. */
        (void)GraphicsReturn();
        return false;
    }
    CoreRect bounds = {48, 68, 2 * WIDTH, 2 * HEIGHT};
    pages = 0;
    TRY(core_backbuffer(ctx, CORE_RASTER_BACK, &screen));
    TRY(core_subview(ctx, screen, bounds, &window));
    TRY(stage_open(ctx, WIDTH, HEIGHT, &stage));
    return load_palette(palette) && load_scene(world, tiles, rows) &&
           load_labels(generation, solved);
}

bool maze_cute_sprite(uint32_t slot, int32_t x, int32_t y, uint32_t tile, uint32_t size)
{
    AevumSceneSprite sprite = {0};
    sprite.x = x - (int32_t)(4u * size);
    sprite.y = y - (int32_t)(4u * size);
    sprite.tile = tile;
    sprite.width = size;
    sprite.height = size;
    return scene_set_sprite(maze, slot, &sprite) == AEVUM_DEVICE_OK;
}

bool maze_cute_clear_crumbs(void)
{
    for (uint32_t slot = 0; slot < CUTE_CRUMBS; slot++) {
        TRY(scene_set_sprite(maze, slot, NULL));
    }
    return true;
}

/* The lamps under the status words and the last label only change color. */
bool maze_cute_status(CuteStatus status)
{
    const uint32_t lit = 0x56e8c6, dark = 0x345166;
    uint32_t colors[4];
    colors[0] = status == CUTE_READY || status == CUTE_FINISHED ? lit : dark;
    colors[1] = status == CUTE_PLAYING ? lit : dark;
    colors[2] = status == CUTE_PAUSED ? 0xffb783 : dark;
    colors[3] = status == CUTE_FINISHED ? lit : 0x090f1e;
    return core_palette(ctx, 0, 61, colors, 4) == AEVUM_DEVICE_OK;
}

bool maze_cute_draw(void)
{
    CoreFrame frame;
    CoreFence fence;
    TRY(core_begin(ctx, &frame));
    if (pages < 2) {
        pages++;
        if (!hud(&frame)) {
            return false;
        }
    }
    TRY(scene_render(&frame, stage.target, maze));
    TRY(stage_show(&frame, window, &stage));
    TRY(core_submit(&frame, &fence));
    TRY(core_wait(ctx, fence, CORE_PUBLISHED, 2000));
    return true;
}

void maze_cute_close(void)
{
    if (ctx != 0) {
        core_close(ctx);
        ctx = 0;
        (void)GraphicsReturn();
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
