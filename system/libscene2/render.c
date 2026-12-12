/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "internal.h"

/* Custom bindings are mutable independently of scene edits. Keep one revision per
 * selected effect for all appearances of this world in a draft. */
static Cons32DeviceStatus capture(SceneWorld *world)
{
    for (uint32_t i = 0; i < SCENE_DRAWS; i++) {
        SceneDraw *draw = &world->draws[i];
        if (draw->effect) {
            SCENE_TRY(gc_override(world->ctx, draw->effect, &draw->inputs));
            SCENE_TRY(gc_capture(draw->effect, &draw->capture));
        }
    }
    return CONS32_DEVICE_OK;
}

static void thaw(SceneWorld *world)
{
    for (uint32_t i = 0; i < SCENE_DRAWS; i++) {
        SceneDraw *draw = &world->draws[i];
        if (draw->capture) {
            gc_uncapture(draw->capture);
            draw->capture = 0;
        }
    }
    world->frozen = false;
}

static void completed(uint32_t id, CoreFence fence)
{
    SceneWorld *world = scene_world(id);
    if (world) {
        if (fence) {
            world->batch.changed = 0;
            world->batch.run = 0;
            world->batch.replacements = false;
        }
        thaw(world);
    }
}

static CoreBinding selected(const SceneDraw *draw)
{
    return draw->effect ? draw->capture : draw->builtin;
}

static Cons32DeviceStatus record(CoreFrame *frame, CoreView target, SceneWorld *world)
{
    const SceneConfig *config = &world->config;
    uint32_t first = 0;
    bool opaque = false;
    /* A custom program can read DST or skip OUT even on an OPAQUE layer. */
    for (uint32_t i = 0; i < config->layer_count; i++) {
        if (config->layers[i].flags == CONS32_SCENE_OPAQUE && !world->draws[i].effect) {
            opaque = true;
            first = i;
        }
    }
    world->draws[0].inputs.slot = 0;
    world->draws[1].inputs.slot = 0;
    if (opaque) {
        SCENE_TRY(gc_begin_opaque(frame, target));
    } else {
        SCENE_TRY(core_begin_bands(frame, target, config->backdrop));
    }
    for (uint32_t i = first; i < config->layer_count; i++) {
        SceneDraw *draw = &world->draws[i];
        SCENE_TRY(gc_layer(frame, selected(draw), &draw->inputs));
    }
    if (config->sprite_count) {
        SceneDraw *draw = &world->draws[SCENE_BATCH];
        SCENE_TRY(gc_sprites(frame, selected(draw), &draw->inputs, &world->batch));
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus render(CoreFrame *frame, CoreView target, SceneId id, bool close)
{
    SceneWorld *world = scene_world(id);
    if (!world || !gc_frame(frame) || gc_in_bands() || world->epoch != gc_epoch() ||
        !scene_views(&world->config)) {
        return CONS32_DEVICE_INVALID;
    }
    GcMark mark;
    gc_mark(&mark);
    Cons32DeviceStatus status = world->frozen ? CONS32_DEVICE_OK : capture(world);
    if (status == CONS32_DEVICE_OK) {
        status = record(frame, target, world);
    }
    if (status == CONS32_DEVICE_OK && close) {
        status = core_end_bands(frame);
    }
    if (status == CONS32_DEVICE_OK && !world->frozen && !gc_hook(completed, id)) {
        status = CONS32_DEVICE_NO_SPACE;
    }
    if (status != CONS32_DEVICE_OK) {
        gc_pp_finish();
        gc_rollback(&mark);
        if (!world->frozen) {
            thaw(world);
        }
        return status;
    }
    GcSceneSource source = {
        &world->batch, &world->frozen, {&world->draws[0].inputs, &world->draws[1].inputs}};
    bool builtin =
        !world->draws[0].effect && !world->draws[1].effect && !world->draws[SCENE_BATCH].effect;
    gc_note_scene(builtin && close ? &source : NULL);
    world->frozen = true;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus scene_begin_bands(CoreFrame *frame, CoreView target, SceneId id)
{
    return render(frame, target, id, false);
}

Cons32DeviceStatus scene_render(CoreFrame *frame, CoreView target, SceneId id)
{
    return render(frame, target, id, true);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
