/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef CONS32_SCENE2_INTERNAL_H
#define CONS32_SCENE2_INTERNAL_H

#include <cons32_scene2.h>

#include "../libgfxcore/core_internal.h"
#include "../libgfxcore/scene.h"

/* Draw order is lower map, upper map, then a single sprite batch. */
#define SCENE_BATCH 2u
#define SCENE_DRAWS 3u
#define SCENE_TRY(call)                                                                            \
    do {                                                                                           \
        Cons32DeviceStatus status_ = (call);                                                       \
        if (status_ != CONS32_DEVICE_OK) {                                                         \
            return status_;                                                                        \
        }                                                                                          \
    } while (0)

typedef struct {
    CoreProgram program;
    CoreBinding builtin, effect, capture;
    GcSceneInputs inputs;
} SceneDraw;

typedef struct {
    SceneId id;
    CoreContext ctx;
    uint32_t epoch;
    bool frozen;
    SceneConfig config;
    SceneDraw draws[SCENE_DRAWS];
    GcSpriteBatch batch;
} SceneWorld;

SceneWorld *scene_world(SceneId id);
Cons32DeviceStatus scene_edit(SceneId id, SceneWorld **out);
bool scene_views(const SceneConfig *config);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
