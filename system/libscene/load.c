/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "internal.h"

/* Each source is a byte surface in the staging asset. Its LOAD copies complete rows
 * to the resident atlas or the consecutive map extents. No LOAD runs during play. */
static Cons32DeviceStatus load_slots(uint32_t index, uint32_t source, uint32_t base,
                                     uint32_t stride, uint32_t rows)
{
    uint32_t size = CONS32_SCENE_XY(stride, rows);
    uint32_t src[16] = {source, size, stride, 0x80000003u};
    uint32_t dst[16] = {base, size, stride, index ? 0x80000023u : 0x80000013u};
    uint32_t copy[16] = {SCENE_SOURCE + index, SCENE_TILES + index, 0, 0, 0, 0, size};

    SCENE_TRY(g2_raw_slot(SCENE_SOURCE + index, src));
    SCENE_TRY(g2_raw_slot(SCENE_TILES + index, dst));
    return g2_raw_slot(SCENE_LOAD + index, copy);
}

static Cons32DeviceStatus upload(uint32_t handle, uint32_t offset, const uint8_t *bytes,
                                 uint32_t length)
{
    uint32_t done;
    SCENE_TRY(g2_asset_upload(handle, offset, bytes, length, &done));
    return done == length ? CONS32_DEVICE_OK : CONS32_DEVICE_IO;
}

static Cons32DeviceStatus stage(const Cons32Scene *config, uint32_t handle, uint32_t vram)
{
    uint32_t tile_bytes = config->tile_count * 32u;
    uint32_t map_offset = 0;
    SCENE_TRY(upload(handle, 0, config->tiles, tile_bytes));
    SCENE_TRY(load_slots(0, vram, 0, 32, config->tile_count));
    for (uint32_t i = 0; i < config->layer_count; i++) {
        const Cons32SceneLayer *layer = &config->layers[i];
        uint32_t stride = layer->width * 2u;
        uint32_t bytes = stride * layer->height;
        uint32_t offset = tile_bytes + map_offset;
        SCENE_TRY(upload(handle, offset, (const uint8_t *)layer->cells, bytes));
        SCENE_TRY(load_slots(1u + i, vram + offset, map_offset, stride, layer->height));
        map_offset += bytes;
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus scene_load(const Cons32Scene *config, const Cons32G2Caps *caps)
{
    static const uint32_t disabled[16] = {0};
    uint32_t loads[4] = {0};
    uint32_t handle, fence, map_bytes = 0;
    Cons32G2Asset asset;

    for (uint32_t i = 0; i < config->layer_count; i++) {
        map_bytes += 2u * config->layers[i].width * config->layers[i].height;
    }
    uint32_t tile_bytes = config->tile_count * 32u;
    if (tile_bytes > caps->tram_input || map_bytes > caps->tram_map) {
        return CONS32_DEVICE_NO_SPACE;
    }
    SCENE_TRY(g2_asset_alloc(tile_bytes + map_bytes, 0, &handle));
    SCENE_TRY(g2_asset_info(handle, &asset));
    SCENE_TRY(g2_raw_begin());
    SCENE_TRY(stage(config, handle, asset.vram));
    for (uint32_t i = 0; i <= config->layer_count; i++) {
        loads[i] = 0x30000000u | (SCENE_LOAD + i);
    }
    SCENE_TRY(g2_raw_words(0, loads, config->layer_count + 2));
    SCENE_TRY(g2_raw_commit(0, &fence));
    SCENE_TRY(g2_frame_wait(fence, CONS32_G2_PUBLISHED, 1000));
    for (uint32_t i = 0; i <= config->layer_count; i++) {
        SCENE_TRY(g2_raw_slot(SCENE_SOURCE + i, disabled));
    }
    return g2_asset_free(handle);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
