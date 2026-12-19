/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_internal.h"

#include "video_internal.h"

#include <stddef.h>

#define RASTER_TRUECOLOUR UINT32_C(2)

bool gfx2_truecolour(const uint8_t *state)
{
    return graphics_is_compact(state) && (video_read(state, VIDEO_RASTER) & RASTER_TRUECOLOUR);
}

uint32_t gfx2_raster_page_bytes(const uint8_t *state)
{
    return gfx2_truecolour(state) ? GFX2_TRUECOLOUR_PAGE_BYTES : GFX2_RASTER_PAGE_BYTES;
}

/* A displayed page's VRAM bytes. Validation keeps every binding inside VRAM. A binding that would
 * run past VRAM yields NULL, which the composition shows as black, so it never reads past VRAM. */
static const uint8_t *front_page(const uint8_t *state, uint32_t binding, uint32_t bytes)
{
    uint32_t vram = reg_read(state, VRAM_BYTES);
    uint32_t address = gfx2_word(state, binding);
    if (vram < bytes || address > vram - bytes) {
        return NULL;
    }
    return state + gfx2_offset_vram(state) + address;
}

/* The displayed raster page, read with a stride of 640 or 1,024 pixels by RASTER: bytes, or
 * XRGB words in true colour. */
const uint8_t *gfx2_front_raster(const uint8_t *state)
{
    uint32_t index = gfx2_word(state, GFX2_RASTER_FRONT) & 1;
    return front_page(state, GFX2_RASTER_PAGE0 + index, gfx2_raster_page_bytes(state));
}

/* The displayed scene page, with a stride of 640. A latched scene size out of range shows no
 * scene, so the composition never reads past the page. */
const uint8_t *gfx2_front_scene(const uint8_t *state)
{
    if (graphics_is_compact(state) || !gfx2_scene_size_valid(gfx2_word(state, GFX2_SCENE_SIZE))) {
        return NULL;
    }
    uint32_t index = gfx2_word(state, GFX2_SCENE_FRONT) & 1;
    return front_page(state, GFX2_SCENE_PAGE0 + index, GFX2_SCENE_PAGE_BYTES);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
