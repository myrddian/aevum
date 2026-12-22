/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum_affine.h>

static void affine_sprite(uint32_t index, uint32_t tile, uint32_t position,
                          uint32_t width, uint32_t height)
{
    volatile uint32_t *sprite = AEVUM_SPRITE(index);

    sprite[0] = AEVUM_PACK_XY(position, position);
    sprite[1] = 0;
    sprite[2] = AEVUM_SPRITE_SIZE(tile, 1, 1);
    sprite[3] = AEVUM_SPRITE_CTRL(1, 1, 0, 0, 0, 3);
    sprite[4] = 65536;
    sprite[5] = 0;
    sprite[6] = 0;
    sprite[7] = 65536;
    sprite[8] = 0;
    sprite[9] = AEVUM_BOX_SIZE(width, height);
}

static int affine_box_checks(void)
{
    uint32_t words[2];
    int32_t identity[4] = {65536, 0, 0, 65536};
    int32_t rotation[4] = {0, -65536, 65536, 0};
    int32_t reflection[4] = {-131072, 0, 0, 65536};
    int32_t singular[4] = {1, 2, 2, 4};
    int32_t near_singular[4] = {1, 0, 0, 1};
    int32_t extreme[4] = {-2147483647 - 1, 0, 1, 65536};

    // Identity with a nonzero pivot gives [-5, 7) × [0, 20).
    aevum_sprite_affine_box(identity, 8, 16, 3, -2, words);
    if (words[0] != 0x0000FFFBu || words[1] != 0x0013000Bu) {
        return 1;
    }
    // Inverse rotation gives [y, -x], before padding.
    aevum_sprite_affine_box(rotation, 8, 16, 3, -2, words);
    if (words[0] != 0xFFF90000u || words[1] != 0x000B0013u) {
        return 2;
    }
    aevum_sprite_affine_box(reflection, 8, 16, 0, 0, words);
    if (words[0] != 0xFFFEFFFAu || words[1] != 0x00130007u) {
        return 3;
    }
    aevum_sprite_affine_box(singular, 8, 16, 0, 0, words);
    if (words[0] != 0 || words[1] != 0) {
        return 4;
    }
    aevum_sprite_affine_box(near_singular, 512, 512, 256, -32768, words);
    if (words[0] != 0x7FFFFC00u || words[1] != 0x07FF07FFu) {
        return 5;
    }
    // The upper inverse numerator for Y exceeds 2^63 after scaling.
    aevum_sprite_affine_box(extreme, 512, 512, 0, -32768, words);
    if (words[0] != 0x7FFEFFFEu || words[1] != 0x02030003u) {
        return 6;
    }
    return 0;
}

int main(void)
{
    volatile uint32_t *tiles = (volatile uint32_t *)AEVUM_TILE_RAM;
    volatile uint32_t *plain = AEVUM_SPRITE(2);

    int box_failure = affine_box_checks();
    if (box_failure != 0) {
        return box_failure << 4;
    }

    *AEVUM_MODE = 0;
    *AEVUM_VIDEO_RASTER = 0;
    *AEVUM_VIDEO_BACKDROP = 0;
    *AEVUM_PRESENT_CONTROL = 1;
    *AEVUM_PRESENT_KEY = 0;
    for (uint32_t i = 0; i < 8; ++i) {
        tiles[8 + i] = 0x44444444u;
        tiles[16 + i] = 0x55555555u;
    }
    affine_sprite(0, 1, 0, 640, 480);
    affine_sprite(1, 2, 2, 336, 256);
    plain[2] = AEVUM_SPRITE_SIZE(1, 1, 1);
    plain[3] = AEVUM_SPRITE_CTRL(1, 0, 0, 0, 0, 3);

    *AEVUM_VIDEO_SUBMIT = 1;
    while (*AEVUM_VIDEO_PUBLISHED != 1) {
    }
    return (*AEVUM_VIDEO_SPRITE_SAMPLES == 393216) |
           ((*AEVUM_VIDEO_SPRITE_RESULT == 0x00010002) << 1) |
           ((*AEVUM_VIDEO_RENDER_EDGES == 98816) << 2) |
           ((*AEVUM_VIDEO_STATUS == 4) << 3);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
