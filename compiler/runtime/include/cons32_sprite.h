/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef CONS32_SPRITE_H
#define CONS32_SPRITE_H

#include <stdint.h>

/* Shared layout for the standalone and managed scene libraries. */
#define CONS32_SCENE_SPRITES 128u
#define CONS32_SCENE_OPAQUE 1u
#define CONS32_SCENE_FLIP_X 4u
#define CONS32_SCENE_FLIP_Y 8u

typedef struct {
    int32_t x, y;                 /* Top left, signed 16-bit pixel coordinates. */
    uint32_t tile, width, height; /* First tile and dimensions in tiles. */
    uint32_t bank, flags;
} Cons32SceneSprite;

/* Packed signed 16-bit (x, y) pairs for consecutive slots. */
#define CONS32_SCENE_XY(x, y) (((uint32_t)(x) & 0xffffu) | ((uint32_t)(y) << 16))

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
