/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef CONS32_SCENE_INTERNAL_H
#define CONS32_SCENE_INTERNAL_H

#include <cons32.h>
#include <cons32_scene.h>
#include <kernel.h>

#define SCENE_XY(x, y) (((uint32_t)(x) & 0xffffu) | ((uint32_t)(y) << 16))
#define SCENE_TRY(call)                                                                            \
    do {                                                                                           \
        Cons32DeviceStatus result = (call);                                                        \
        if (result != CONS32_DEVICE_OK) {                                                          \
            return result;                                                                         \
        }                                                                                          \
    } while (0)

/* The load list and the render list reuse free slots after the load fence. */
enum {
    SCENE_RASTER = 1,
    SCENE_TILES = 3,
    SCENE_MAP = 4,
    SCENE_SOURCE = 6,
    SCENE_LOAD = 32,
    SCENE_BASE = 32,
    SCENE_KEYED = 33,
    SCENE_SPR = 34,
    SCENE_BACKDROP = 35,
    SCENE_SCROLL = 36,
    SCENE_KEYED_UPPER = 38,
    SCENE_SPRITES = 40
};

Cons32DeviceStatus scene_load(const Cons32Scene *config, const Cons32G2Caps *caps);
Cons32DeviceStatus scene_compile(const Cons32Scene *config, uint32_t output_bytes);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
