/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef GC_SCENE_H
#define GC_SCENE_H

#include <cons32_gfxcore.h>
#include <stdbool.h>

typedef struct {
    CoreView surfaces[3];
    uint32_t scroll, layer, slot;
} GcSceneInputs;

/* The scene owns these packed CPU records. For sparse edits an index is
 * dirty only when its hint points back into the live prefix of dirty[].
 * Dispatch costs depend on geometry and fetch charge, independently of placement. */
#define GC_SPRITES 128u
typedef struct {
    uint32_t y, range, aligned, shifted, cost;
} GcMotion;

typedef struct {
    uint32_t owner, count, changed, revision;
    bool replacements;
    bool replaced[GC_SPRITES];
    uint8_t dirty[GC_SPRITES], hint[GC_SPRITES];
    uint32_t records[4 * GC_SPRITES];
    uint32_t width, height, rows, cycles, table, total;
    /* Nonzero for a single consecutive XY edit. The first slot is run - 1.
     * In that case dirty, hint and replaced have not been materialized. */
    uint32_t run;
    GcMotion motion[GC_SPRITES];
} GcSpriteBatch;

/* The recorder supplies these live fields only for built-in scene draws. */
typedef struct {
    GcSpriteBatch *batch;
    bool *frozen;
    const GcSceneInputs *scroll[2];
} GcSceneSource;

void gc_note_scene(const GcSceneSource *source);
Cons32DeviceStatus gc_override(CoreContext ctx, CoreBinding binding, const GcSceneInputs *inputs);
void gc_retain(CoreBinding binding);
void gc_unretain(CoreBinding binding);
Cons32DeviceStatus gc_capture(CoreBinding binding, CoreBinding *out);
void gc_uncapture(CoreBinding binding);
Cons32DeviceStatus gc_begin_opaque(CoreFrame *frame, CoreView target);
Cons32DeviceStatus gc_layer(CoreFrame *frame, CoreBinding binding, GcSceneInputs *inputs);
Cons32DeviceStatus gc_sprites(CoreFrame *frame, CoreBinding binding, GcSceneInputs *inputs,
                              GcSpriteBatch *batch);
Cons32DeviceStatus gc_reserve_sprites(const GcSpriteBatch *batch);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
