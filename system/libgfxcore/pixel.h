/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef GC_PIXEL_H
#define GC_PIXEL_H

#include "core_internal.h"
#include "scene.h"

#define GC_TEX 1u
#define GC_TILE 2u
#define GC_MAP 3u
#define GC_NUMERIC 4u

typedef struct {
    CoreProgram id;
    uint32_t *words;
    uint32_t pairs, charge, expanded;
    uint32_t samples[8], uniforms, tables, refs;
    bool dst, numerical;
    uint8_t sample_end;
} GcProgram;

typedef struct {
    CoreBinding id;
    GcProgram *program;
    CoreView surfaces[8], rows, lookup[4];
    uint32_t uniform[28], remap[4][64];
    uint32_t first, count, tables, assigned, refs;
} GcBinding;

GcBinding *gc_binding(CoreBinding id);
uint32_t gc_constant(const uint32_t *words, uint32_t count);
bool gc_ready(const GcBinding *b, const GcSceneInputs *inputs);
bool gc_disjoint(const GcBinding *b, CoreView target);
bool gc_clear_aliases(const GcBinding *b, CoreView target);
bool gc_emit_state(const GcBinding *b, GcSceneInputs *inputs, bool sprite);
bool gc_replay(const uint32_t *words, uint32_t count, uint32_t cost, uint32_t bytes);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
