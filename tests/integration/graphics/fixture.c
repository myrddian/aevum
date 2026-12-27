/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum_affine.h>

/* Returns 0, or the number of the first wrong bounding box from the affine sprite arithmetic
 * that LIBGFX uses. */
int main(void)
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

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
