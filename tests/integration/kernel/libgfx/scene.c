/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "probe.h"

static uint32_t tile[8] = {
    0x11111111u, 0x11111111u, 0x11111111u, 0x11111111u,
    0x11111111u, 0x11111111u, 0x11111111u, 0x11111111u,
};
static uint16_t map[] = {1, 0};

static int32_t scene_inputs(void)
{
    AevumGfxBackground background = {
        AEVUM_BG_CTRL(1, 2, 0, 0, 0, 1, 1), 0, 0, {65536, 0, 0, 65536}, 0, 0,
    };
    AevumGfxSprite sprite = {
        4, 4, 4, 4, 1, 1, 1, AEVUM_GFX_SPRITE_ENABLE | AEVUM_GFX_SPRITE_AFFINE,
        1, 1, {0, -65536, 65536, 0}, {0, 0, 0, 0},
    };
    uint32_t color = 0;

    OK(gfx_scene_size(16, 16, 0));
    OK(gfx_tile_upload(1, (const uint8_t *)tile, sizeof(tile)));
    CHECK(gfx_tile_upload(1, (const uint8_t *)tile, 31) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_tile_upload(8192, (const uint8_t *)tile, 32) == AEVUM_DEVICE_INVALID);
    CHECK(AEVUM_TILE_RAM[32] == 0x11 && AEVUM_TILE_RAM[63] == 0x11);
    OK(gfx_map_upload(1, 0, map, sizeof(map)));
    CHECK(gfx_map_upload(1, 16383, map, sizeof(map)) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_map_upload(1, 0, (const uint16_t *)((const uint8_t *)map + 1), 2) ==
          AEVUM_DEVICE_INVALID);
    CHECK(AEVUM_MAP(1)[0] == 1 && AEVUM_MAP(1)[1] == 0);
    OK(gfx_scene_palette_set(17, 0xabcdefu));
    CHECK(gfx_scene_palette_set(17, 0xabcdef00u) == AEVUM_DEVICE_INVALID);
    OK(gfx_scene_palette_get(17, &color));
    CHECK(color == 0xabcdefu);
    OK(gfx_sprite_box(&sprite.matrix, 8, 8, 4, 4, &sprite.box));
    CHECK(sprite.box.x == -6 && sprite.box.y == -6 && sprite.box.width == 12 && sprite.box.height == 12);
    OK(gfx_scene_sprite(0, &sprite));
    sprite.box.width = 2049;
    CHECK(gfx_scene_sprite(0, &sprite) == AEVUM_DEVICE_INVALID);
    CHECK(AEVUM_SPRITE(0)[8] == AEVUM_PACK_XY(-6, -6) && AEVUM_SPRITE(0)[9] == AEVUM_BOX_SIZE(12, 12));
    OK(gfx_scene_background(1, &background));
    CHECK(gfx_scene_background(0, &background) == AEVUM_DEVICE_INVALID && *AEVUM_BG_CONTROL(0) == 0);
    background.control = 0x2000u;
    CHECK(gfx_scene_background(1, &background) == AEVUM_DEVICE_INVALID);
    return 0;
}

static int32_t scene_fence(void)
{
    uint32_t fence = 0;
    uint32_t count = *AEVUM_VIDEO_PUBLISHED;
    uint32_t active = *AEVUM_SCENE_COPPER_STATUS;
    uint32_t other = 0x12345678u;
    OK(gfx_copper_begin(AEVUM_GFX_COPPER_SCENE));
    CHECK(gfx_copper_move(480, AEVUM_COPPER_BACKDROP, 1) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_copper_move(0, AEVUM_COPPER_SCENE_RGB(0), 0) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_copper_move(0, AEVUM_COPPER_BACKDROP, 256) == AEVUM_DEVICE_INVALID);
    OK(gfx_copper_move(1, AEVUM_COPPER_BACKDROP, 3));
    CHECK(gfx_copper_move(0, AEVUM_COPPER_BACKDROP, 4) == AEVUM_DEVICE_INVALID);
    OK(gfx_copper_commit(0));
    CHECK(*AEVUM_SCENE_COPPER_STATUS == active);
    OK(gfx_scene_submit(&fence));
    CHECK(fence == count + 1u && *AEVUM_SCENE_COPPER_STATUS == *AEVUM_SCENE_COPPER);
    /* 512 + 256 BG samples / 8 + 25 sprite edges + one MOVE and two checks. */
    CHECK(*AEVUM_VIDEO_RENDER_EDGES == 572 && *AEVUM_VIDEO_SPRITE_SAMPLES == 100);
    CHECK(gfx_scene_submit(&other) == AEVUM_DEVICE_BUSY && other == 0x12345678u);
    CHECK(gfx_scene_size(1, 1, 0) == AEVUM_DEVICE_BUSY);
    CHECK(gfx_copper_disable(AEVUM_GFX_COPPER_SCENE, 0) == AEVUM_DEVICE_BUSY);
    CHECK(gfx_scene_poll(fence + 1u) == AEVUM_DEVICE_CONFLICT);
    OK(gfx_scene_wait(fence));
    CHECK(*AEVUM_VIDEO_PUBLISHED == fence);
    OK(gfx_scene_poll(fence));
    OK(gfx_sprites_disable(0, 128));
    OK(gfx_copper_begin(AEVUM_GFX_COPPER_SCENE));
    OK(gfx_copper_commit(0));
    CHECK(*AEVUM_SCENE_COPPER_STATUS != *AEVUM_SCENE_COPPER);
    OK(gfx_scene_submit(&other));
    CHECK(other == fence + 1u && *AEVUM_VIDEO_RENDER_EDGES == 545);
    CHECK(gfx_scene_poll(fence) == AEVUM_DEVICE_CONFLICT);
    OK(gfx_scene_wait(other));
    return 0;
}

static int32_t display_copper(void)
{
    uint32_t before = *AEVUM_VIDEO_FRAME;
    uint32_t frame = 0;
    OK(gfx_copper_begin(AEVUM_GFX_COPPER_DISPLAY));
    CHECK(gfx_copper_move(768, AEVUM_COPPER_RASTER_RGB(0), 0) == AEVUM_DEVICE_INVALID);
    /* Peripherals v11 adds targets 005-007 and 040-07F; 008-03F stay invalid. */
    CHECK(gfx_copper_move(0, 8, 0) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_copper_move(0, 0x3f, 0) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_copper_move(0, AEVUM_COPPER_GLYPH_CONTROL, 6) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_copper_move(0, AEVUM_COPPER_GLYPH_FONT, 0x1000) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_copper_move(0, AEVUM_COPPER_REGION(15, 3) + 1u, 0) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_copper_move(0, AEVUM_COPPER_PRESENT_CONTROL, 4) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_copper_move(0, AEVUM_COPPER_PRESENT_KEY, 256) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_copper_move(0, AEVUM_COPPER_SCENE_RGB(17), 0xffabcdefu) == AEVUM_DEVICE_INVALID);
    for (uint32_t n = 0; n < 8u; n++) {
        OK(gfx_copper_move(0, AEVUM_COPPER_RASTER_RGB(n), n));
    }
    CHECK(gfx_copper_move(0, AEVUM_COPPER_RASTER_RGB(8), 8) == AEVUM_DEVICE_INVALID);
    for (uint32_t n = 8; n < 1023u; n++) {
        OK(gfx_copper_move(n / 8u, AEVUM_COPPER_RASTER_RGB(8), 0xffffff));
    }
    CHECK(gfx_copper_move(128, AEVUM_COPPER_RASTER_RGB(8), 1) == AEVUM_DEVICE_INVALID);
    CHECK(*AEVUM_DISPLAY_COPPER == 0 && *AEVUM_DISPLAY_COPPER_STATUS == 0);
    OK(gfx_copper_commit(&frame));
    uint32_t old = *AEVUM_DISPLAY_COPPER;
    CHECK(frame != before && (old & 1u) && *AEVUM_DISPLAY_COPPER_STATUS == old);
    OK(gfx_copper_begin(AEVUM_GFX_COPPER_DISPLAY));
    OK(gfx_copper_commit(0));
    CHECK(*AEVUM_DISPLAY_COPPER_STATUS == (old ^ 2u));
    OK(gfx_copper_disable(AEVUM_GFX_COPPER_DISPLAY, &frame));
    CHECK(*AEVUM_DISPLAY_COPPER_STATUS == 0 && *AEVUM_DISPLAY_COPPER == 0);
    return 0;
}

static int32_t fixed_arithmetic(void)
{
    int32_t raw = 99;
    CHECK(gfx_sin(0) == 0 && gfx_sin(16384) == 65536 && gfx_cos(0) == 65536);
    CHECK(gfx_sin(32768) == 0 && gfx_sin(49152) == -65536);
    CHECK(gfx_sin(-1) == -402 && gfx_sin(63) == 0 && gfx_sin(64) == 402);
    OK(gfx_fixed_mul(-1, 32768, &raw));
    CHECK(raw == -1);
    CHECK(gfx_fixed_mul(0x40000000, 0x40000000, &raw) == AEVUM_DEVICE_INVALID && raw == -1);
    AevumGfxMatrix quarter = {0, -65536, 65536, 0};
    OK(gfx_matrix_mul(&quarter, &quarter, &quarter));
    CHECK(quarter.pa == -65536 && quarter.pb == 0 && quarter.pc == 0 && quarter.pd == -65536);
    return 0;
}

static int32_t buffered_bands(void)
{
    AevumGfxBand bands[] = {
        {-512, 512, 0, 0, 100, 1, 12}, {256, 256, 0, 0, 100, 1, 9}, {256, 1024, 0, 0, 100, 1, 3},
    };
    OK(gfx_fill(0, 100, 4, 2, 0));
    bands[2].color = 256;
    CHECK(gfx_buffered_bands(bands, 3) == AEVUM_DEVICE_INVALID);
    bands[2].color = 3;
    bands[2].right_step = 2147483647;
    CHECK(gfx_buffered_bands(bands, 3) == AEVUM_DEVICE_INVALID);
    bands[2].right_step = 512;
    bands[2].right = 8388607;
    CHECK(gfx_buffered_bands(bands, 3) == AEVUM_DEVICE_INVALID);
    CHECK(PIXEL_640(0, 100) == 0 && PIXEL_640(1, 100) == 0);
    bands[2].right = 1024;
    bands[2].right_step = 0;
    __builtin_di();
    AevumDeviceStatus status = gfx_buffered_bands(bands, 3);
    uint32_t enabled = __builtin_rdctx(7);
    __builtin_ei();
    CHECK(status == AEVUM_DEVICE_OK && enabled == 0);
    CHECK(PIXEL_640(0, 100) == 12 && PIXEL_640(1, 100) == 3 && PIXEL_640(3, 100) == 3);

    AevumGfxBand slope = {128, 384, 256, 256, 100, 2, 7};
    OK(gfx_clip(0, 101, 4, 1));
    OK(gfx_buffered_bands(&slope, 1));
    CHECK(PIXEL_640(0, 100) == 12 && PIXEL_640(0, 101) == 0);
    CHECK(PIXEL_640(1, 101) == 7 && PIXEL_640(2, 101) == 0);
    OK(gfx_clip(0, 0, 640, 480));
    return 0;
}

static int32_t band_flip_conflict(void)
{
    AevumGfxBand band = {0, 512, 0, 0, 100, 1, 12};
    uint32_t edges = *AEVUM_BLIT_EDGES;
    __builtin_di();
    *AEVUM_RASTER_FLIP = AEVUM_BUFFER_640;
    AevumDeviceStatus status = gfx_buffered_bands(&band, 1);
    uint32_t enabled = __builtin_rdctx(7);
    __builtin_ei();
    CHECK(status == AEVUM_DEVICE_CONFLICT && enabled == 0);
    CHECK(*AEVUM_BLIT_EDGES == edges);
    return 0;
}

int32_t probe_scene(void)
{
    if (!probe_selected("scene")) {
        return 0;
    }
    OK(gfx_open(AEVUM_GFX_BUFFERED_640, AEVUM_GFX_HIDDEN));
    CHECK(*AEVUM_MODE == 1);
    OK(gfx_reveal());
    CHECK(*AEVUM_MODE == 0);
    CHECK(gfx_reveal() == AEVUM_DEVICE_INVALID);
    int32_t line = buffered_bands();
    if (line == 0) {
        line = scene_inputs();
    }
    if (line == 0) {
        line = scene_fence();
    }
    if (line == 0) {
        line = display_copper();
    }
    if (line == 0) {
        line = fixed_arithmetic();
    }
    if (line == 0) {
        line = band_flip_conflict();
    }
    if (line != 0) {
        return line;
    }
    OK(gfx_close());
    OK(gfx_open(AEVUM_GFX_DEFAULT, 0));
    CHECK(*AEVUM_MODE == 0 && *AEVUM_VIDEO_RASTER == 1);
    CHECK(gfx_scene_poll(*AEVUM_VIDEO_PUBLISHED) == AEVUM_DEVICE_CONFLICT);
    CHECK(gfx_copper_move(0, AEVUM_COPPER_BACKDROP, 0) == AEVUM_DEVICE_INVALID);
    OK(gfx_close());
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
