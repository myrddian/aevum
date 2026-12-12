/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "internal.h"
#include <string.h>

#define WORLDS 4u
#define TILE_LOWER 0x20020000u
#define TILE_UPPER 0x20040000u
#define SPR 0x30000000u
#define KEY_ZERO 0x40080000u
#define OUT 0x5c000000u

static SceneWorld worlds[WORLDS];

SceneWorld *scene_world(SceneId id)
{
    for (uint32_t i = 0; i < WORLDS; i++) {
        if (id && worlds[i].id == id && gc_context(worlds[i].ctx)) {
            return &worlds[i];
        }
    }
    return NULL;
}

Cons32DeviceStatus scene_edit(SceneId id, SceneWorld **out)
{
    SceneWorld *world = scene_world(id);
    if (!world) {
        return CONS32_DEVICE_INVALID;
    }
    if (world->frozen) {
        return CONS32_DEVICE_BUSY;
    }
    *out = world;
    return CONS32_DEVICE_OK;
}

static bool dimension(uint32_t n)
{
    return n == 32 || n == 64 || n == 128;
}

bool scene_views(const SceneConfig *config)
{
    CoreSurface info;
    if (!gc_view(config->tiles, &info) || info.space != CORE_INPUT || info.bpp != 4 ||
        info.width != 64 || info.height != config->tile_count || info.stride != 32) {
        return false;
    }
    for (uint32_t i = 0; i < config->layer_count; i++) {
        const SceneLayer *layer = &config->layers[i];
        if (!gc_view(layer->cells, &info) || info.space != CORE_MAP || info.bpp != 8 ||
            info.width != 2 * layer->width || info.height != layer->height ||
            info.stride != info.width) {
            return false;
        }
    }
    return true;
}

static bool valid(const SceneConfig *config)
{
    if (!gc_buffer(config, sizeof(*config)) || !config->tile_count || config->tile_count > 4096 ||
        config->layer_count > 2 || config->sprite_count > CONS32_SCENE_SPRITES ||
        config->backdrop > 255) {
        return false;
    }
    for (uint32_t i = 0; i < config->layer_count; i++) {
        const SceneLayer *layer = &config->layers[i];
        if (!dimension(layer->width) || !dimension(layer->height) ||
            layer->block > (config->tile_count - 1) / 1024u || layer->flags > CONS32_SCENE_OPAQUE) {
            return false;
        }
    }
    return scene_views(config);
}

static void set_views(SceneWorld *world, const SceneConfig *config)
{
    world->config = *config;
    for (uint32_t i = 0; i < SCENE_DRAWS; i++) {
        CoreView *views = world->draws[i].inputs.surfaces;
        views[0] = config->tiles;
        for (uint32_t j = 0; j < config->layer_count; j++) {
            views[j + 1] = config->layers[j].cells;
        }
    }
}

static uint32_t size_code(uint32_t n)
{
    return n == 32 ? 0 : (n == 64 ? 1 : 2);
}

static Cons32DeviceStatus builtin(SceneWorld *world, uint32_t i)
{
    SceneDraw *draw = &world->draws[i];
    uint32_t words[4] = {SPR, KEY_ZERO, 0, OUT};
    uint32_t pairs = 2;
    if (i != SCENE_BATCH) {
        const SceneLayer *layer = &world->config.layers[i];
        draw->inputs.layer =
            (size_code(layer->width) << 4) | (size_code(layer->height) << 6) | (layer->block << 8);
        words[0] = i == 0 ? TILE_LOWER : TILE_UPPER;
        if (layer->flags == CONS32_SCENE_OPAQUE) {
            pairs = 1;
            words[1] = OUT;
        }
    }
    SCENE_TRY(core_program(world->ctx, CORE_PP_V1, words, pairs, &draw->program));
    return core_bind(world->ctx, draw->program, &draw->builtin);
}

static void release(SceneWorld *world)
{
    for (uint32_t i = 0; i < SCENE_DRAWS; i++) {
        SceneDraw *draw = &world->draws[i];
        if (draw->effect) {
            gc_unretain(draw->effect);
        }
        if (draw->builtin) {
            core_drop_binding(world->ctx, draw->builtin);
        }
        if (draw->program) {
            core_drop_program(world->ctx, draw->program);
        }
    }
    world->batch.owner = 0;
    world->id = 0;
}

Cons32DeviceStatus scene_attach(CoreContext ctx, const SceneConfig *config, SceneId *out)
{
    if (!gc_context(ctx) || !gc_buffer(out, sizeof(*out)) || !valid(config)) {
        return CONS32_DEVICE_INVALID;
    }
    for (uint32_t i = 0; i < WORLDS; i++) {
        SceneWorld *world = &worlds[i];
        if (world->id && world->ctx == ctx) {
            continue;
        }
        /* A new context has already retired the previous context's bindings. */
        memset(world, 0, sizeof(*world));
        world->ctx = ctx;
        world->epoch = gc_epoch();
        set_views(world, config);
        for (uint32_t j = 0; j < SCENE_DRAWS; j++) {
            if (j < config->layer_count || (j == SCENE_BATCH && config->sprite_count)) {
                Cons32DeviceStatus status = builtin(world, j);
                if (status != CONS32_DEVICE_OK) {
                    release(world);
                    return status;
                }
            }
        }
        world->id = gc_gen();
        if (!world->id) {
            release(world);
            return CONS32_DEVICE_NO_SPACE;
        }
        world->batch.owner = world->id;
        world->batch.count = config->sprite_count;
        *out = world->id;
        return CONS32_DEVICE_OK;
    }
    return CONS32_DEVICE_NO_SPACE;
}

Cons32DeviceStatus scene_detach(SceneId id)
{
    SceneWorld *world;
    SCENE_TRY(scene_edit(id, &world));
    release(world);
    return CONS32_DEVICE_OK;
}

/* A restore preserves CPU programs. Recreate invalidated default bindings as one unit. */
static Cons32DeviceStatus restore(SceneWorld *world)
{
    CoreBinding fresh[SCENE_DRAWS] = {0};
    for (uint32_t i = 0; i < SCENE_DRAWS; i++) {
        CoreProgram program = world->draws[i].program;
        if (!program) {
            continue;
        }
        Cons32DeviceStatus status = core_bind(world->ctx, program, &fresh[i]);
        if (status != CONS32_DEVICE_OK) {
            for (uint32_t j = 0; j < i; j++) {
                if (fresh[j]) {
                    core_drop_binding(world->ctx, fresh[j]);
                }
            }
            return status;
        }
    }
    for (uint32_t i = 0; i < SCENE_DRAWS; i++) {
        world->draws[i].builtin = fresh[i];
    }
    world->epoch = gc_epoch();
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus scene_rebind(SceneId id, CoreView tiles, const CoreView *maps, uint32_t count)
{
    SceneWorld *world;
    SCENE_TRY(scene_edit(id, &world));
    if (count != world->config.layer_count || (count && !gc_buffer(maps, count * sizeof(*maps)))) {
        return CONS32_DEVICE_INVALID;
    }
    SceneConfig config = world->config;
    config.tiles = tiles;
    for (uint32_t i = 0; i < count; i++) {
        config.layers[i].cells = maps[i];
    }
    if (!scene_views(&config)) {
        return CONS32_DEVICE_INVALID;
    }
    if (world->epoch != gc_epoch()) {
        SCENE_TRY(restore(world));
    }
    world->batch.revision++;
    set_views(world, &config);
    return CONS32_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
