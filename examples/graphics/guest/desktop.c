/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../demo.h"
#include "stage.h"

#include <aevum_draw.h>
#include <aevum_pp.h>
#include <aevum_scene2.h>
#include <kernel.h>
#include <stdbool.h>
#include <stddef.h>

enum {
    CLIENT_X = 104,
    CLIENT_Y = 112,
    COVER_X = 600, /* The window in front of the picture */
    COVER_Y = 400,
    COLORS = 57,
    EMBLEM_TILE_COUNT = DEMO_EMBLEM_TILES * DEMO_EMBLEM_TILES,
    DESK_COLOR = 0x49,
    FRAME_COLOR = 0x6d,
    COVER_COLOR = 0x92,
};

#define TRY(call)                                                                                  \
    do {                                                                                           \
        if ((call) != AEVUM_DEVICE_OK) {                                                           \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

static uint32_t art[(DEMO_SCENERY_TILES + EMBLEM_TILE_COUNT) * 8];
static uint16_t map0[DEMO_MAP_ENTRIES];
static uint16_t map1[DEMO_MAP_ENTRIES];
static uint32_t palette[COLORS];
static CoreContext ctx;
static CoreView screen, client;
static DemoStage stage;
static SceneId scenery;
static CoreBinding emblem;
static uint32_t pages; /* Pages that already hold the still parts of the desktop */

static bool load_palette(void)
{
    static const uint32_t desk = 0x484855, border = 0x6d6d55, cover = 0x9191aa;
    TRY(core_palette(ctx, 0, 0, palette, COLORS));
    TRY(core_palette(ctx, 0, DESK_COLOR, &desk, 1));
    TRY(core_palette(ctx, 0, FRAME_COLOR, &border, 1));
    TRY(core_palette(ctx, 0, COVER_COLOR, &cover, 1));
    return true;
}

/* The turning emblem is one sprite, sampled through a matrix that changes on every frame. */
static bool load_emblem(CoreResource memory)
{
    CoreView tiles;
    CoreProgram program;
    PPProgram code;
    uint32_t side = DEMO_EMBLEM_TILES - 1u;
    pp_begin(&code);
    pp_emit(&code, pp_spr_aff(0, 0), pp_key(0, 0));
    pp_emit(&code, pp_nop(), pp_out(0));
    TRY(pp_end(&code));
    TRY(stage_tiles(ctx, memory, DEMO_SCENERY_TILES, EMBLEM_TILE_COUNT, &tiles));
    TRY(core_program(ctx, CORE_PP_V1, code.words, code.pairs, &program));
    TRY(core_bind(ctx, program, &emblem));
    TRY(core_bind_surface(ctx, emblem, 0, tiles));
    TRY(core_bind_uniform(ctx, emblem, 24,
                          AEVUM_SCENE_XY(DEMO_SCENE_WIDTH / 2, DEMO_SCENE_HEIGHT / 2)));
    TRY(core_bind_uniform(ctx, emblem, 25, AEVUM_SCENE_XY(DEMO_EMBLEM_PIVOT, DEMO_EMBLEM_PIVOT)));
    TRY(core_bind_uniform(ctx, emblem, 26, (side << 16) | (side << 24)));
    TRY(core_bind_uniform(ctx, emblem, 27, 2u << 8));
    return true;
}

static bool load_scene(void)
{
    DemoScenery source = {art, map0, map1, palette};
    CoreResource memory;
    SceneConfig config = {0};
    config.tile_count = DEMO_SCENERY_TILES;
    config.layer_count = 2;
    demo_load_scenery(&source);
    demo_load_emblem(art + DEMO_SCENERY_TILES * 8, palette);
    TRY(stage_upload(ctx, art, sizeof(art), &memory));
    TRY(stage_tiles(ctx, memory, 0, DEMO_SCENERY_TILES, &config.tiles));
    /* The sky is behind the hills and the clouds. */
    for (uint32_t i = 0; i < 2; i++) {
        SceneLayer *layer = &config.layers[i];
        layer->width = 64;
        layer->height = 32;
        TRY(stage_map(ctx, i == 0 ? map1 : map0, 64, 32, &layer->cells));
    }
    config.layers[0].flags = AEVUM_SCENE_OPAQUE;
    TRY(scene_attach(ctx, &config, &scenery));
    return load_emblem(memory) && load_palette();
}

static bool open_desktop(void)
{
    CoreRect bounds = {CLIENT_X, CLIENT_Y, 2 * DEMO_SCENE_WIDTH, 2 * DEMO_SCENE_HEIGHT};
    TRY(core_backbuffer(ctx, CORE_RASTER_BACK, &screen));
    TRY(core_subview(ctx, screen, bounds, &client));
    TRY(stage_open(ctx, DEMO_SCENE_WIDTH, DEMO_SCENE_HEIGHT, &stage));
    return load_scene();
}

static bool fill(CoreFrame *frame, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color)
{
    CoreRect area = {x, y, w, h};
    return draw_fill(frame, screen, area, color, 0) == AEVUM_DEVICE_OK;
}

static bool draw_picture(CoreFrame *frame, uint32_t tick)
{
    int32_t matrix[4];
    CoreRect whole = {0, 0, DEMO_SCENE_WIDTH, DEMO_SCENE_HEIGHT};
    demo_sprite_matrix(tick, matrix);
    for (uint32_t i = 0; i < 4; i++) {
        TRY(core_bind_uniform(ctx, emblem, 18 + i, (uint32_t)matrix[i]));
    }
    TRY(scene_begin_bands(frame, stage.target, scenery));
    TRY(core_draw(frame, emblem, whole));
    TRY(core_end_bands(frame));
    TRY(stage_show(frame, client, &stage));
    return true;
}

static bool draw(uint32_t tick)
{
    CoreFrame frame;
    CoreFence fence;
    TRY(scene_set_scroll(scenery, 1, (int32_t)(tick & 511u), 0));
    TRY(core_begin(ctx, &frame));
    if (pages < 2) {
        pages++;
        if (!fill(&frame, 0, 0, 1024, 768, DESK_COLOR) ||
            !fill(&frame, 96, 88, 656, 512, FRAME_COLOR)) {
            return false;
        }
    }
    if (!draw_picture(&frame, tick) || !fill(&frame, COVER_X, COVER_Y, 360, 300, COVER_COLOR)) {
        return false;
    }
    TRY(core_submit(&frame, &fence));
    TRY(core_wait(ctx, fence, CORE_PUBLISHED, 2000));
    return true;
}

int main(void)
{
    if (core_open(CORE_1024, 0, &ctx) != AEVUM_DEVICE_OK) {
        return 1;
    }
    bool ready = open_desktop();
    bool quit = false;
    while (ready && !quit) {
        ready = draw(*AEVUM_VIDEO_FRAME);
        if (KeyAvail()) {
            int32_t key = GetChar();
            quit = key == 'q' || key == 'Q' || key == 3;
        }
    }
    return core_close(ctx) == AEVUM_DEVICE_OK && ready ? 0 : 1;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
