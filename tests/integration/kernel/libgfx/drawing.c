/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "probe.h"

static int32_t palette(void)
{
    uint32_t rgb, prior;

    OK(gfx_palette_get(92, &prior));
    OK(gfx_palette_set(92, 0x012345u));
    OK(gfx_palette_get(92, &rgb));
    CHECK(rgb == 0x012345u);
    CHECK(gfx_palette_set(92, 0x1000000u) == AEVUM_DEVICE_INVALID);
    OK(gfx_palette_get(92, &rgb));
    CHECK(rgb == 0x012345u);
    OK(gfx_palette_set(92, prior));
    return 0;
}

/* Rectangles and rows and columns that the clip cuts. */
static int32_t outlines(void)
{
    OK(gfx_clip(1, 1, 10, 10));
    OK(gfx_rect(0, 0, 4, 4, 43));
    OK(gfx_rect(6, 4, 1, 4, 12));
    OK(gfx_rect(5, 9, 3, 1, 10));
    OK(gfx_hline(-1, 2, 3, 11));
    OK(gfx_vline(2, -1, 3, 25));
    OK(gfx_clip(0, 0, 640, 480));
    return probe_show("fills");
}

static int32_t line_octants(void)
{
    static const int32_t ends[8][2] = {
        {5, 2}, {2, 5}, {-2, 5}, {-5, 2}, {-5, -2}, {-2, -5}, {2, -5}, {5, -2}
    };

    for (uint32_t i = 0; i < 8; ++i) {
        int32_t x = 20 + 14 * (int32_t)i;
        OK(gfx_line(x + ends[i][0], 30 + ends[i][1], x, 30, 41 + i));
    }
    OK(gfx_line(-3, 3, 35, 3, 49));
    CHECK(gfx_line(-32769, 0, 0, 0, 1) == AEVUM_DEVICE_INVALID);
    OK(gfx_fill(32767, 32767, 1024, 768, 1));
    return probe_show("lines");
}

/* A row of colours 0 to 79 copied over itself to the right, then back without colour 35. */
static int32_t overlap(void)
{
    uint8_t row[80];
    AevumGfxBlit copy = {0, 0, 0, 60, 5, 60, 72, 1, 0};

    for (uint32_t x = 0; x < sizeof(row); ++x) {
        row[x] = (uint8_t)x;
    }
    OK(gfx_raster_copy(0, 60, row, sizeof(row), sizeof(row), 1));
    OK(gfx_blit(&copy));
    OK(probe_show("overlap"));
    copy.source_x = 5;
    copy.destination_x = 0;
    copy.key = 35;
    OK(gfx_blit_key(&copy));
    return probe_show("keyed");
}

/* A direct session applies the logic mode: XOR fills, copies, keyed copies, lines and outlines
 * change the pixels once and restore them when drawn again. */
static int32_t direct_logic(void)
{
    AevumGfxBlit copy = {0, 0, 0, 100, 20, 110, 8, 1, 0};

    OK(gfx_fill(0, 100, 40, 20, 0x30));
    OK(gfx_pixel(3, 100, 0x0C));
    for (uint32_t pass = 0; pass < 2u; ++pass) {
        OK(gfx_blit_mode(AEVUM_GFX_XOR));
        OK(gfx_fill(4, 104, 9, 3, 0x0F));
        OK(gfx_blit(&copy));
        copy.key = 0x30;
        OK(gfx_blit_key(&copy));
        copy.key = 0;
        OK(gfx_line(0, 115, 20, 119, 0x03));
        OK(gfx_rect(25, 101, 10, 8, 0xC0));
        OK(gfx_blit_mode(AEVUM_GFX_REPLACE));
        OK(probe_show(pass == 0 ? "xor" : "restored"));
    }
    return 0;
}

/* A bitmap filled by the step form, whose rows of 5 bytes lie 7 apart, drawn with a key across
 * the left edge of the page, then copied from the raster and back. */
static int32_t bitmaps(void)
{
    static const uint8_t bytes[12] = {1, 2, 3, 4, 5, 0, 0, 6, 7, 8, 9, 10};
    AevumGfxProgress next;
    uint32_t bitmap;

    OK(gfx_bitmap_alloc(5, 2, &bitmap));
    CHECK(gfx_bitmap_upload_begin(bitmap, 11, 7) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_bitmap_upload_begin(bitmap, 12, 7) == AEVUM_DEVICE_PENDING);
    CHECK(gfx_progress(&next) == AEVUM_DEVICE_PENDING && next.offset == 0 && next.length == 5);
    CHECK(gfx_step(bytes, 4, 0) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_step(bytes, 5, 0) == AEVUM_DEVICE_PENDING);
    CHECK(gfx_progress(&next) == AEVUM_DEVICE_PENDING && next.offset == 7 && next.length == 5);
    OK(gfx_step(bytes + 7, 5, 0));

    OK(gfx_fill(0, 140, 12, 8, 15));
    AevumGfxBlit copy = {bitmap, 0, 0, 0, -2, 142, 5, 2, 4};
    OK(gfx_blit_key(&copy));
    AevumGfxBlit back = {0, bitmap, 0, 142, 0, 0, 3, 2, 0};
    OK(gfx_blit(&back));
    AevumGfxBlit again = {bitmap, 0, 0, 0, 4, 142, 3, 2, 0};
    OK(gfx_blit(&again));
    OK(gfx_bitmap_free(bitmap));
    CHECK(gfx_blit(&again) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_bitmap_free(bitmap) == AEVUM_DEVICE_INVALID);
    return probe_show("bitmaps");
}

/* gfx_raster_copy: a rectangle of RAM to the page, and its argument checks. */
static int32_t raster_copy(void)
{
    static uint8_t source[4 * 64];

    for (uint32_t i = 0; i < sizeof(source); i++) {
        source[i] = (uint8_t)(40u + i % 61u);
    }
    OK(gfx_raster_copy(100, 160, source + 3, 64, 60, 4));
    CHECK(gfx_raster_copy(-1, 0, source, 64, 4, 1) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_raster_copy(637, 0, source, 64, 4, 1) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_raster_copy(0, 479, source, 64, 4, 2) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_raster_copy(0, 0, source, 3, 4, 1) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_raster_copy(0, 0, source, 0x80000000u, 4, 3) == AEVUM_DEVICE_INVALID);
    OK(gfx_raster_copy(0, 0, source, 64, 0, 0));
    OK(gfx_raster_copy(0, 0, source, 64, 0, 5));
    return probe_show("raster");
}

int32_t probe_drawing(void)
{
    int32_t fills = probe_selected("fills"), lines = probe_selected("lines");
    int32_t blits = probe_selected("blits");

    if (!fills && !lines && !blits) {
        return 0;
    }
    OK(gfx_open(AEVUM_GFX_DIRECT_640, 0));
    OK(gfx_fill(0, 0, 640, 480, 0));
    int32_t result = fills ? palette() : 0;
    if (result == 0 && fills) {
        result = outlines();
    }
    if (result == 0 && lines) {
        result = line_octants();
    }
    if (result == 0 && blits) {
        result = overlap();
    }
    if (result == 0 && blits) {
        result = direct_logic();
    }
    if (result == 0 && blits) {
        result = bitmaps();
    }
    if (result == 0 && blits) {
        result = raster_copy();
    }
    if (result) {
        return result;
    }
    OK(gfx_close());
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
