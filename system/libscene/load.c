/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "internal.h"

/* Keep the asset alive for every replay until g2_close releases the session. */
static Cons32DeviceStatus upload(uint32_t handle, uint32_t offset, const uint8_t *bytes,
                                 uint32_t length)
{
    uint32_t done;
    SCENE_TRY(g2_asset_upload(handle, offset, bytes, length, &done));
    return done == length ? CONS32_DEVICE_OK : CONS32_DEVICE_IO;
}

static Cons32DeviceStatus stage(const Cons32Scene *config, uint32_t handle)
{
    uint32_t tile_bytes = config->tile_count * 32u;
    uint32_t map_offset = 0;
    SCENE_TRY(upload(handle, 0, config->tiles, tile_bytes));
    SCENE_TRY(g2_raw_managed(SCENE_TILES, handle, 0, 64, config->tile_count, 32, CONS32_G2_INPUT4));
    for (uint32_t i = 0; i < config->layer_count; i++) {
        const Cons32SceneLayer *layer = &config->layers[i];
        uint32_t stride = layer->width * 2u;
        uint32_t bytes = stride * layer->height;
        uint32_t offset = tile_bytes + map_offset;
        SCENE_TRY(upload(handle, offset, (const uint8_t *)layer->cells, bytes));
        SCENE_TRY(g2_raw_managed(SCENE_TILES + 1u + i, handle, offset, stride, layer->height,
                                 stride, CONS32_G2_MAP8));
        map_offset += bytes;
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus scene_load(const Cons32Scene *config, const Cons32G2Caps *caps)
{
    uint32_t handle, map_bytes = 0;
    for (uint32_t i = 0; i < config->layer_count; i++) {
        map_bytes += 2u * config->layers[i].width * config->layers[i].height;
    }
    uint32_t tile_bytes = config->tile_count * 32u;
    if (tile_bytes > caps->tram_input || map_bytes > caps->tram_map) {
        return CONS32_DEVICE_NO_SPACE;
    }
    SCENE_TRY(g2_asset_alloc(tile_bytes + map_bytes, 0, &handle));
    SCENE_TRY(g2_raw_begin());
    return stage(config, handle);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
