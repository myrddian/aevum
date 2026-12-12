/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "internal.h"
#include <string.h>

Cons32DeviceStatus scene_set_scroll(SceneId id, uint32_t layer, int32_t x, int32_t y)
{
    SceneWorld *world;
    SCENE_TRY(scene_edit(id, &world));
    if (layer >= world->config.layer_count) {
        return CONS32_DEVICE_INVALID;
    }
    /* Every map dimension is a power of two. Reduce even INT32_MIN before sampling. */
    const SceneLayer *map = &world->config.layers[layer];
    uint32_t sx = (uint32_t)x & (map->width * 8u - 1u);
    uint32_t sy = (uint32_t)y & (map->height * 8u - 1u);
    world->draws[layer].inputs.scroll = CONS32_SCENE_XY(sx, sy);
    return CONS32_DEVICE_OK;
}

static bool coordinate(int32_t value)
{
    return value >= -32768 && value <= 32767;
}

static bool valid_sprite(const Cons32SceneSprite *sprite, uint32_t tiles)
{
    return gc_buffer(sprite, sizeof(*sprite)) && coordinate(sprite->x) && coordinate(sprite->y) &&
           sprite->width && sprite->width <= 64 && sprite->height && sprite->height <= 64 &&
           sprite->tile < tiles && sprite->width * sprite->height <= tiles - sprite->tile &&
           sprite->bank < 16 && !(sprite->flags & ~(CONS32_SCENE_FLIP_X | CONS32_SCENE_FLIP_Y));
}

static void changed(GcSpriteBatch *batch, uint32_t slot)
{
    /* A second edit can overlap a packed run or replace a whole sprite.
     * Expand once, then use the usual sparse merge and replacement rules. */
    if (batch->run) {
        uint32_t first = batch->run - 1;
        for (uint32_t i = 0; i < batch->changed; i++) {
            batch->dirty[i] = (uint8_t)(first + i);
            batch->hint[first + i] = (uint8_t)i;
            batch->replaced[first + i] = false;
        }
        batch->run = 0;
    }
    uint32_t index = batch->hint[slot];
    if (index >= batch->changed || batch->dirty[index] != slot) {
        batch->replaced[slot] = false;
        batch->hint[slot] = (uint8_t)batch->changed;
        batch->dirty[batch->changed++] = (uint8_t)slot;
    }
}

Cons32DeviceStatus scene_set_sprite(SceneId id, uint32_t slot, const Cons32SceneSprite *sprite)
{
    SceneWorld *world;
    SCENE_TRY(scene_edit(id, &world));
    if (slot >= world->config.sprite_count ||
        (sprite && !valid_sprite(sprite, world->config.tile_count))) {
        return CONS32_DEVICE_INVALID;
    }
    uint32_t *record = &world->batch.records[4 * slot];
    if (sprite == NULL) {
        memset(record, 0, 4 * sizeof(*record));
    } else {
        record[0] = CONS32_SCENE_XY(sprite->x, sprite->y);
        record[1] = 0;
        record[2] = sprite->tile | ((sprite->width - 1u) << 16) | ((sprite->height - 1u) << 24);
        record[3] = 1u | sprite->flags | (sprite->bank << 8);
    }
    changed(&world->batch, slot);
    world->batch.replacements = true;
    world->batch.replaced[slot] = true;
    world->batch.motion[slot].range = 0;
    return CONS32_DEVICE_OK;
}

static void move(GcSpriteBatch *batch, uint32_t slot, uint32_t xy)
{
    if (batch->records[4 * slot] != xy) {
        batch->records[4 * slot] = xy;
        changed(batch, slot);
    }
}

Cons32DeviceStatus scene_set_position(SceneId id, uint32_t slot, int32_t x, int32_t y)
{
    SceneWorld *world;
    SCENE_TRY(scene_edit(id, &world));
    if (slot >= world->config.sprite_count || !coordinate(x) || !coordinate(y)) {
        return CONS32_DEVICE_INVALID;
    }
    move(&world->batch, slot, CONS32_SCENE_XY(x, y));
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus scene_set_positions(SceneId id, uint32_t first, const uint32_t *xy,
                                       uint32_t count)
{
    SceneWorld *world;
    SCENE_TRY(scene_edit(id, &world));
    uint32_t limit = world->config.sprite_count;
    if (first > limit || count > limit - first || (count && !gc_buffer(xy, count * sizeof(*xy)))) {
        return CONS32_DEVICE_INVALID;
    }
    GcSpriteBatch *batch = &world->batch;
    if (!batch->changed && count) {
        uint32_t *record = batch->records + 4 * first;
        while (count && *record == *xy) {
            record += 4;
            xy++;
            first++;
            count--;
        }
        uint32_t left = count;
        while (left && *record != *xy) {
            *record = *xy++;
            record += 4;
            left--;
        }
        if (left != count) {
            batch->run = first + 1;
            batch->changed = count - left;
            first += batch->changed;
            count = left;
        }
    }
    for (uint32_t i = 0; i < count; i++) {
        move(batch, first + i, xy[i]);
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus select_program(SceneWorld *world, uint32_t i, CoreBinding binding)
{
    SceneDraw *draw = &world->draws[i];
    if (binding) {
        SCENE_TRY(gc_override(world->ctx, binding, &draw->inputs));
        gc_retain(binding);
    }
    if (draw->effect) {
        gc_unretain(draw->effect);
    }
    world->batch.revision++;
    draw->effect = binding;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus scene_layer_program(SceneId id, uint32_t layer, CoreBinding binding)
{
    SceneWorld *world;
    SCENE_TRY(scene_edit(id, &world));
    if (layer >= world->config.layer_count) {
        return CONS32_DEVICE_INVALID;
    }
    return select_program(world, layer, binding);
}

Cons32DeviceStatus scene_sprite_program(SceneId id, CoreBinding binding)
{
    SceneWorld *world;
    SCENE_TRY(scene_edit(id, &world));
    if (!world->config.sprite_count) {
        return CONS32_DEVICE_INVALID;
    }
    return select_program(world, SCENE_BATCH, binding);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
