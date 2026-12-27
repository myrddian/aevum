/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "session.h"

/* The raster and bitmap calls once each, with their argument checks. */
static int32_t raster_calls(void)
{
    static const uint8_t bytes[32] = {1, 2, 3, 4};
    AevumGfxBlit copy = {0, 0, 0, 0, 16, 16, 8, 8, 0};
    uint32_t handle = 0;

    OK(gfx_font_reload());
    OK(gfx_line(0, 0, 5, 5, 1));
    OK(gfx_line_begin(5, 5, 0, 9, 1));
    OK(gfx_blit(&copy));
    OK(gfx_blit_key(&copy));
    OK(gfx_blit_begin(&copy, 0));
    CHECK(gfx_expand(0, 0, 0, 8, 8, 1, 2) == AEVUM_DEVICE_INVALID);
    OK(gfx_bitmap_alloc(8, 4, &handle));
    CHECK(gfx_bitmap_upload(handle, bytes, 31, 8) == AEVUM_DEVICE_INVALID);
    OK(gfx_bitmap_upload(handle, bytes, 32, 8));
    OK(gfx_expand(3, 3, handle, 64, 4, 1, 2));
    copy.source = handle;
    OK(gfx_blit(&copy));
    OK(gfx_raster_copy(0, 0, bytes, 4, 4, 4));
    CHECK(gfx_raster_copy(1021, 0, bytes, 4, 4, 4) == AEVUM_DEVICE_INVALID);
    OK(gfx_bitmap_free(handle));
    CHECK(gfx_bitmap_free(handle) == AEVUM_DEVICE_INVALID);
    return 0;
}

#define UNAVAILABLE(call) CHECK((call) == AEVUM_DEVICE_FAULT_UNAVAILABLE)

/* V2 has one raster and no scene, regions or glyph plane: each of their calls says so. */
static int32_t scene_calls(void)
{
    static const uint32_t tile[8] = {0x11111111u};
    static const uint16_t entries[2] = {1, 2};
    AevumGfxBackground background = {0, 0, 0, {0x10000, 0, 0, 0x10000}, 0, 0};
    AevumGfxSprite sprite = {0, 0, 0, 0, 0, 1, 1, 0, 0, 0, {0x10000, 0, 0, 0x10000}, {0, 0, 0, 0}};
    AevumGfxComposition placed = {0, 0, 0, {0, 0, 640, 480}, 0};
    uint32_t fence = 0, job = 0, rgb = 0;

    UNAVAILABLE(gfx_tile_upload(0, (const uint8_t *)tile, 32));
    UNAVAILABLE(gfx_tile_upload_prepare(0, (const uint8_t *)tile, 32, &job));
    UNAVAILABLE(gfx_map_upload(0, 0, entries, 4));
    UNAVAILABLE(gfx_scene_size(320, 240, 0));
    UNAVAILABLE(gfx_scene_background(0, &background));
    UNAVAILABLE(gfx_scene_sprite(0, &sprite));
    UNAVAILABLE(gfx_sprites_disable(0, 1));
    UNAVAILABLE(gfx_scene_compose(&placed));
    UNAVAILABLE(gfx_scene_submit(&fence));
    UNAVAILABLE(gfx_scene_submit_next(0, &fence));
    UNAVAILABLE(gfx_scene_palette_set(7, 1));
    UNAVAILABLE(gfx_scene_palette_get(7, &rgb));
    UNAVAILABLE(gfx_copper_begin(AEVUM_GFX_COPPER_SCENE));
    UNAVAILABLE(gfx_copper_off_begin(AEVUM_GFX_COPPER_SCENE));
    CHECK(fence == 0 && job == 0 && rgb == 0);
    return 0;
}

static int32_t plane_calls(void)
{
    static const uint8_t glyph[16] = {0x81, 0x42, 0x24, 0x18};
    static AevumGfxDisplayBank bank;
    AevumGfxRegion region = {8, 8, 64, 48, 0, 0, 1, 1};
    AevumGfxGlyphs glyphs = {0, AEVUM_GFX_GLYPH_8X16, 0, 0, 0};
    uint32_t cells[4] = {0x101u, 0x102u, 0x103u, 0x104u};

    UNAVAILABLE(gfx_region_set(1, &region));
    UNAVAILABLE(gfx_glyphs(&glyphs));
    UNAVAILABLE(gfx_glyph_load(200, glyph, 16));
    UNAVAILABLE(gfx_glyph_rows(10, 60, cells, 4, 4, 1));
    UNAVAILABLE(gfx_glyph_move(10, 61, 10, 60, 4, 1));
    UNAVAILABLE(gfx_display_capture(&bank));
    CHECK(gfx_reveal() == AEVUM_DEVICE_INVALID);
    return 0;
}

/* The raster palette, its Copper and the damage lists. */
static int32_t display_calls(void)
{
    AevumGfxRect mark = {10, 20, 4, 5}, areas[AEVUM_GFX_DAMAGE_LIMIT];
    uint32_t rgb = 0, prior = 0, count = 0, generation = 0, frame = 0;

    OK(gfx_palette_get(92, &prior));
    OK(gfx_palette_set(92, 0x012345u));
    OK(gfx_palette_get(92, &rgb));
    CHECK(rgb == 0x012345u);
    OK(gfx_palette_set(92, prior));
    OK(gfx_damage_add(&mark));
    OK(gfx_damage_read(areas, AEVUM_GFX_DAMAGE_LIMIT, &count, &generation));
    OK(gfx_damage_ack(generation));

    OK(gfx_copper_begin(AEVUM_GFX_COPPER_DISPLAY));
    OK(gfx_copper_move(100, AEVUM_COPPER_RASTER_RGB(3), 0x102030u));
    OK(gfx_copper_commit(&frame));
    OK(gfx_copper_disable(AEVUM_GFX_COPPER_DISPLAY, &frame));
    return 0;
}

int32_t session_calls(void)
{
    OK(gfx_open(AEVUM_GFX_BUFFERED_1024, 0));
    static int32_t (*const groups[])(void) = {raster_calls, scene_calls, plane_calls, display_calls};
    int32_t result = 0;

    for (uint32_t i = 0; result == 0 && i < sizeof(groups) / sizeof(groups[0]); i++) {
        result = groups[i]();
    }
    if (result != 0) {
        return result;
    }
    OK(gfx_close());
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
