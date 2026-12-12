/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef CONS32_SCENE2_H
#define CONS32_SCENE2_H

#include <cons32_gfxcore.h>
#include <cons32_sprite.h>

/* Managed LIBSCENE v2. The caller owns the CORE context, views and frame.
 * See spec/abi/libscene-v2.md for residency, ordering and override rules. */
typedef uint32_t SceneId;

typedef struct {
    CoreView cells;
    uint32_t width, height, block, flags;
} SceneLayer;

typedef struct {
    CoreView tiles;
    uint32_t tile_count, layer_count, sprite_count, backdrop;
    SceneLayer layers[2];
} SceneConfig;

Cons32DeviceStatus scene_attach(CoreContext ctx, const SceneConfig *config, SceneId *out);
Cons32DeviceStatus scene_rebind(SceneId id, CoreView tiles, const CoreView *maps, uint32_t count);
Cons32DeviceStatus scene_set_scroll(SceneId id, uint32_t layer, int32_t x, int32_t y);
Cons32DeviceStatus scene_set_sprite(SceneId id, uint32_t slot, const Cons32SceneSprite *sprite);
Cons32DeviceStatus scene_set_position(SceneId id, uint32_t slot, int32_t x, int32_t y);
Cons32DeviceStatus scene_set_positions(SceneId id, uint32_t first, const uint32_t *xy,
                                       uint32_t count);
/* Zero restores the built-in program. Overrides borrow the binding. */
Cons32DeviceStatus scene_layer_program(SceneId id, uint32_t layer, CoreBinding binding);
Cons32DeviceStatus scene_sprite_program(SceneId id, CoreBinding binding);
/* Begin leaves the group open for overlays. Render closes it. */
Cons32DeviceStatus scene_begin_bands(CoreFrame *frame, CoreView target, SceneId id);
Cons32DeviceStatus scene_render(CoreFrame *frame, CoreView target, SceneId id);
Cons32DeviceStatus scene_detach(SceneId id);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
