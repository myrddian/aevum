/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef AEVUM_SCENE_INTERNAL_H
#define AEVUM_SCENE_INTERNAL_H

#include <aevum.h>
#include <aevum_scene.h>
#include <kernel.h>

#define SCENE_TRY(call)                                                                            \
    do {                                                                                           \
        AevumDeviceStatus result = (call);                                                        \
        if (result != AEVUM_DEVICE_OK) {                                                          \
            return result;                                                                         \
        }                                                                                          \
    } while (0)

enum {
    SCENE_RASTER = 1,
    SCENE_TILES = 3,
    SCENE_MAP = 4,
    SCENE_BASE = 32,
    SCENE_KEYED = 33,
    SCENE_SPR = 34,
    SCENE_BACKDROP = 35,
    SCENE_SCROLL = 36,
    SCENE_KEYED_UPPER = 38,
    SCENE_SPRITES = 40
};

AevumDeviceStatus scene_load(const AevumScene *config, const AevumG2Caps *caps);
AevumDeviceStatus scene_compile(const AevumScene *config, uint32_t output_bytes);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
