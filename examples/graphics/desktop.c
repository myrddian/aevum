/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "demo.h"

#include <aevum_affine.h>

enum {
    RASTER_WIDTH = 1024,
    RASTER_HEIGHT = 768,
    CLIENT_X = 104,
    CLIENT_Y = 112,
    CLIENT_WIDTH = 2 * DEMO_SCENE_WIDTH,
    CLIENT_HEIGHT = 2 * DEMO_SCENE_HEIGHT,
    CLIENT_KEY = 0xFE,
};

static void fill_rect(uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t index)
{
    volatile uint32_t *raster = (volatile uint32_t *)AEVUM_HIRES_FRAMEBUFFER;
    uint32_t pixels = index * 0x01010101u;
    uint32_t words = width / 4;
    volatile uint32_t *start = raster + y * (RASTER_WIDTH / 4) + x / 4;

    // All rectangle boundaries are word-aligned. Set up each row's pointers
    // once so the inner loop only writes consecutive raster words.
    for (uint32_t row = 0; row < height; ++row) {
        volatile uint32_t *pixel = start;
        volatile uint32_t *end = start + words;
        for (; pixel != end; ++pixel) {
            *pixel = pixels;
        }
        start += RASTER_WIDTH / 4;
    }
}

static void draw_desktop(void)
{
    *AEVUM_VIDEO_RASTER = 1;
    fill_rect(0, 0, RASTER_WIDTH, RASTER_HEIGHT, 0x49);
    fill_rect(96, 88, 656, 512, 0x6D);
    fill_rect(CLIENT_X, CLIENT_Y, CLIENT_WIDTH, CLIENT_HEIGHT, CLIENT_KEY);
    fill_rect(600, 400, 360, 300, 0x92);

    *AEVUM_VIDEO_SCENE_SIZE = AEVUM_PACK_XY(DEMO_SCENE_WIDTH, DEMO_SCENE_HEIGHT);
    *AEVUM_PRESENT_ORIGIN = AEVUM_PACK_XY(CLIENT_X, CLIENT_Y);
    *AEVUM_PRESENT_CLIP_ORIGIN = AEVUM_PACK_XY(CLIENT_X, CLIENT_Y);
    *AEVUM_PRESENT_CLIP_SIZE = AEVUM_PACK_XY(CLIENT_WIDTH, CLIENT_HEIGHT);
    *AEVUM_PRESENT_KEY = CLIENT_KEY;
    *AEVUM_PRESENT_CONTROL = 3;
}

static void submit_scene(uint32_t frame)
{
    volatile uint32_t *sprite = AEVUM_SPRITE(0);
    int32_t matrix[4];
    uint32_t box[2];

    *AEVUM_BG_SCROLL(0) = AEVUM_PACK_XY(frame, 0);
    demo_sprite_matrix(frame, matrix);
    aevum_sprite_affine_box(matrix, DEMO_EMBLEM_SIZE, DEMO_EMBLEM_SIZE,
                             DEMO_EMBLEM_PIVOT, DEMO_EMBLEM_PIVOT, box);
    for (int word = 0; word < 4; ++word) {
        sprite[4 + word] = (uint32_t)matrix[word];
    }
    sprite[8] = box[0];
    sprite[9] = box[1];
    *AEVUM_VIDEO_SUBMIT = 1;
}

int main(void)
{
    draw_desktop();
    DemoScenery scenery = {
        (volatile uint32_t *)AEVUM_TILE_RAM, AEVUM_MAP(0), AEVUM_MAP(1), AEVUM_SCENE_PALETTE,
    };
    demo_load_scenery(&scenery);
    demo_load_emblem(scenery.tiles + 8 * DEMO_EMBLEM_BASE, scenery.palette);
    *AEVUM_BG_CONTROL(0) = AEVUM_BG_CTRL(1, 2, 1, 0, 0, 0, 0);
    *AEVUM_BG_CONTROL(1) = AEVUM_BG_CTRL(1, 3, 1, 0, 0, 0, 0);
    volatile uint32_t *sprite = AEVUM_SPRITE(0);
    sprite[0] = AEVUM_PACK_XY(DEMO_SCENE_WIDTH / 2, DEMO_SCENE_HEIGHT / 2);
    sprite[1] = AEVUM_PACK_XY(DEMO_EMBLEM_PIVOT, DEMO_EMBLEM_PIVOT);
    sprite[2] = AEVUM_SPRITE_SIZE(DEMO_EMBLEM_BASE, DEMO_EMBLEM_TILES, DEMO_EMBLEM_TILES);
    sprite[3] = AEVUM_SPRITE_CTRL(1, 1, 0, 0, 1, 2);

    for (;;) {
        while ((*AEVUM_VIDEO_STATUS & 3u) != 0) {
        }
        uint32_t frame = *AEVUM_VIDEO_FRAME;
        submit_scene(frame);
        while (*AEVUM_VIDEO_FRAME == frame) {
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
