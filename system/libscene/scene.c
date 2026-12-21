/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "internal.h"
#include "../include/address_limit.h"
#include <string.h>

/* Only a first edit adds a slot to the patch list. Further edits overwrite its
 * pending value. An unchanged submit visits no layer or sprite. */
typedef struct {
    uint32_t value, index;
} Position;

static struct {
    bool open;
    int32_t owner;
    uint32_t layers, sprites, tiles, count;
    Position scroll[2], xy[CONS32_SCENE_SPRITES];
    Cons32G2Patch patches[2 + CONS32_SCENE_SPRITES];
} scene;

static bool owned(void)
{
    return scene.open && scene.owner == TaskId();
}

static bool buffer(const void *pointer, uint32_t size, uint32_t mask)
{
    uint32_t address = (uint32_t)pointer;
    uint32_t limit = program_limit();
    return address != 0 && (address & mask) == 0 && address < limit && size <= limit - address;
}

static bool dimension_valid(uint32_t cells)
{
    return cells == 32 || cells == 64 || cells == 128;
}

static bool valid(const Cons32Scene *config)
{
    if (!buffer(config, sizeof(*config), 3) || config->layer_count > 2 ||
        config->sprite_count > CONS32_SCENE_SPRITES || config->backdrop > 255 ||
        !config->tile_count || config->tile_count > 4096 ||
        !buffer(config->tiles, config->tile_count * 32u, 0)) {
        return false;
    }
    for (uint32_t i = 0; i < config->layer_count; i++) {
        const Cons32SceneLayer *layer = &config->layers[i];
        if (!dimension_valid(layer->width) || !dimension_valid(layer->height) ||
            layer->block > (config->tile_count - 1u) / 1024u ||
            layer->flags > CONS32_SCENE_OPAQUE ||
            !buffer(layer->cells, layer->width * layer->height * 2u, 1)) {
            return false;
        }
    }
    return true;
}

Cons32DeviceStatus scene_open(const Cons32Scene *config)
{
    Cons32G2Caps caps;
    if (scene.open) {
        return CONS32_DEVICE_BUSY;
    }
    if (!valid(config)) {
        return CONS32_DEVICE_INVALID;
    }
    SCENE_TRY(g2_open(config->mode, 0));
    Cons32DeviceStatus status = g2_caps(&caps);
    if (status == CONS32_DEVICE_OK) {
        status = scene_load(config, &caps);
    }
    if (status == CONS32_DEVICE_OK) {
        status = scene_compile(config, caps.tram_output);
    }
    if (status != CONS32_DEVICE_OK) {
        g2_close();
        return status;
    }
    memset(&scene, 0, sizeof(scene));
    scene.open = true;
    scene.owner = TaskId();
    scene.tiles = config->tile_count;
    scene.layers = config->layer_count;
    scene.sprites = config->sprite_count;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus scene_close(void)
{
    if (!owned()) {
        return CONS32_DEVICE_INVALID;
    }
    SCENE_TRY(g2_close());
    scene.open = false;
    return CONS32_DEVICE_OK;
}

/* The index is a hint. It is live only if the queue points back to this
 * slot. Dropping count clears the entire queue without revisiting each edit. */
static void positions(Position *pos, uint32_t slot, const uint32_t *xy, uint32_t count)
{
    uint32_t used = scene.count;
    for (uint32_t i = 0; i < count; i++, pos++, slot++) {
        uint32_t value = xy[i];
        if (pos->value == value) {
            continue;
        }
        uint32_t index = pos->index;
        if (index >= used || scene.patches[index].slot != slot) {
            index = used++;
            pos->index = index;
            scene.patches[index].slot = slot;
            /* Every edit targets word zero. The queue is zeroed at open. */
        }
        pos->value = value;
        scene.patches[index].value = value;
    }
    scene.count = used;
}

Cons32DeviceStatus scene_scroll(uint32_t layer, int32_t x, int32_t y)
{
    if (!owned() || layer >= scene.layers) {
        return CONS32_DEVICE_INVALID;
    }
    uint32_t xy = CONS32_SCENE_XY(x, y);
    positions(&scene.scroll[layer], SCENE_SCROLL + layer, &xy, 1);
    return CONS32_DEVICE_OK;
}

static bool coordinate(int32_t v)
{
    return v >= -32768 && v <= 32767;
}

Cons32DeviceStatus scene_move(uint32_t slot, int32_t x, int32_t y)
{
    if (!owned() || slot >= scene.sprites || !coordinate(x) || !coordinate(y)) {
        return CONS32_DEVICE_INVALID;
    }
    uint32_t xy = CONS32_SCENE_XY(x, y);
    positions(&scene.xy[slot], SCENE_SPRITES + slot, &xy, 1);
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus scene_move_many(uint32_t first, const uint32_t *xy, uint32_t count)
{
    if (!owned() || first > scene.sprites || count > scene.sprites - first ||
        (count && !buffer(xy, count * sizeof(*xy), 3))) {
        return CONS32_DEVICE_INVALID;
    }
    positions(&scene.xy[first], SCENE_SPRITES + first, xy, count);
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus scene_sprite(uint32_t slot, const Cons32SceneSprite *sprite)
{
    if (!owned() || slot >= scene.sprites) {
        return CONS32_DEVICE_INVALID;
    }
    uint32_t words[16] = {0};
    if (sprite != NULL) {
        if (!buffer(sprite, sizeof(*sprite), 3) || !coordinate(sprite->x) ||
            !coordinate(sprite->y) || !sprite->width || sprite->width > 64 || !sprite->height ||
            sprite->height > 64 || sprite->tile >= scene.tiles ||
            sprite->width * sprite->height > scene.tiles - sprite->tile || sprite->bank > 15 ||
            (sprite->flags & ~(CONS32_SCENE_FLIP_X | CONS32_SCENE_FLIP_Y))) {
            return CONS32_DEVICE_INVALID;
        }
        words[0] = CONS32_SCENE_XY(sprite->x, sprite->y);
        words[2] = sprite->tile | ((sprite->width - 1u) << 16) | ((sprite->height - 1u) << 24);
        words[3] = 1u | sprite->flags | (sprite->bank << 8);
    }
    SCENE_TRY(g2_raw_slot(SCENE_SPRITES + slot, words));
    /* A replacement wins over a move already queued for this slot. */
    Position *pos = &scene.xy[slot];
    pos->value = words[0];
    if (pos->index < scene.count && scene.patches[pos->index].slot == SCENE_SPRITES + slot) {
        scene.patches[pos->index].value = words[0];
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus scene_submit(uint32_t *fence)
{
    if (!owned() || !buffer(fence, sizeof(*fence), 3)) {
        return CONS32_DEVICE_INVALID;
    }
    if (scene.count) {
        SCENE_TRY(g2_raw_patch(scene.patches, scene.count));
        scene.count = 0;
    }
    return g2_raw_commit(CONS32_G2_RAW_FLIP_RASTER, fence);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
