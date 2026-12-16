/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "../libpp/encoding.h"
#include "pixel.h"
#include "storage.h"

#include <cons32_g2_driver.h>
#include <cons32_gfx2.h>
#include <string.h>

#define PROGRAMS 32u
#define BINDINGS 32u
#define CAPTURES 16u

static GcProgram programs[PROGRAMS];
/* Keep the large program payload off the task stack. Copy only the live pairs. */
static uint32_t program_words[PROGRAMS][512];
static GcBinding bindings[BINDINGS + CAPTURES];

void gc_pp_reset(bool lost)
{
    gc_pp_finish();
    for (uint32_t i = 0; i < BINDINGS + CAPTURES; i++) {
        bindings[i].id = 0;
    }
    for (uint32_t i = 0; i < PROGRAMS; i++) {
        programs[i].refs = 0;
        if (!lost) {
            programs[i].id = 0;
        }
    }
}

static bool require_sample(GcProgram *p, uint32_t s, uint32_t type)
{
    uint32_t old = p->samples[s];
    if ((old == GC_TILE && type == GC_NUMERIC) || (old == GC_NUMERIC && type == GC_TILE)) {
        return false;
    }
    if (old && (old == GC_MAP) != (type == GC_MAP)) {
        return false;
    }
    if (type > old) {
        p->samples[s] = type;
    }
    if (s >= p->sample_end) {
        p->sample_end = (uint8_t)(s + 1);
    }
    return true;
}

/* Record implicit sampler uniforms as well as explicit LDU instructions. */
static bool sample(GcProgram *p, uint32_t fetch)
{
    uint32_t op = fetch >> 28;
    uint32_t mode = (fetch >> 23) & 3u;
    if (op == 0 || op == 4) {
        p->dst = p->dst || op == 4;
        return true;
    }
    if (mode) {
        p->charge = 2;
    }
    if (mode == 1) {
        p->uniforms |= op == 3 ? 0x003c0000u : 0x00fc0000u;
    }
    if (op == 3) {
        p->uniforms |= 0x0f000000u;
    } else if (mode == 0) {
        p->uniforms |= 1u << 16;
    }
    if (op == 2) {
        p->uniforms |= 1u << 17;
        if (!require_sample(p, (fetch >> 17) & 7u, GC_MAP)) {
            return false;
        }
    }
    uint32_t tex = (fetch & 0xe0000u) ? GC_NUMERIC : GC_TEX;
    return require_sample(p, (fetch >> 20) & 7u, op == 1 ? tex : GC_TILE);
}

static GcProgram *lookup(CoreProgram id)
{
    for (uint32_t i = 0; i < PROGRAMS; i++) {
        if (programs[i].id == id) {
            return &programs[i];
        }
    }
    return NULL;
}

Cons32DeviceStatus core_program(CoreContext ctx, uint32_t isa, const uint32_t *words,
                                uint32_t pairs, CoreProgram *out)
{
    if (!gc_context(ctx) || isa != CORE_PP_V1 || !pairs || pairs > 256 ||
        !gc_buffer(words, 8 * pairs) || !gc_buffer(out, 4)) {
        return CONS32_DEVICE_INVALID;
    }
    GcProgram code = {0};
    bool extended = pairs > 16;
    uint32_t caps = 1;
    code.pairs = pairs;
    code.charge = 1;
    for (uint32_t i = 0; i < pairs; i++) {
        uint32_t fetch = words[2 * i];
        uint32_t alu = words[2 * i + 1];
        if ((fetch >> 28) == 1 && (fetch & 0xe0000u)) {
            caps |= CONS32_GFX2_CAP_NUMERIC_TEX;
        }
        extended |= (fetch & 0x7e0u) != 0 || (alu >> 26) >= 24;
        if (!pp_pair_valid(fetch, alu) || !sample(&code, fetch)) {
            return CONS32_DEVICE_INVALID;
        }
        if ((alu >> 26) == PP_LDU) {
            code.uniforms |= 1u << (alu & 31u);
        } else if ((alu >> 26) == PP_REMAP) {
            code.tables |= 1u << (alu & 3u);
        }
    }
    code.expanded = pp_length(words, pairs);
    if (!code.expanded) {
        return CONS32_DEVICE_INVALID;
    }
    if (extended || caps != 1) {
        Cons32DeviceStatus status = g2_driver_pp_check(caps);
        if (status != CONS32_DEVICE_OK) {
            return gc_result(status);
        }
    }
    code.numerical = (words[2 * pairs - 1] >> 26) == 26;
    GcProgram *p = lookup(0);
    if (!p) {
        gc_shortage(CORE_POOL, 1, 0);
        return CONS32_DEVICE_NO_SPACE;
    }
    code.words = program_words[p - programs];
    memcpy(code.words, words, 8 * pairs);
    code.id = gc_gen();
    if (!code.id) {
        gc_shortage(CORE_POOL, 1, 0);
        return CONS32_DEVICE_NO_SPACE;
    }
    *p = code;
    *out = code.id;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus core_drop_program(CoreContext ctx, CoreProgram program)
{
    GcProgram *p = lookup(program);
    if (!gc_context(ctx) || !program || !p) {
        return CONS32_DEVICE_INVALID;
    }
    if (p->refs) {
        return CONS32_DEVICE_BUSY;
    }
    p->id = 0;
    return CONS32_DEVICE_OK;
}

static GcBinding *find(uint32_t first, uint32_t end, CoreBinding id)
{
    for (uint32_t i = first; i < end; i++) {
        if (bindings[i].id == id) {
            return &bindings[i];
        }
    }
    return NULL;
}

GcBinding *gc_binding(CoreBinding id)
{
    return id ? find(0, BINDINGS + CAPTURES, id) : NULL;
}

static GcBinding *editable(CoreContext ctx, CoreBinding id)
{
    return id && gc_context(ctx) ? find(0, BINDINGS, id) : NULL;
}

Cons32DeviceStatus core_bind(CoreContext ctx, CoreProgram program, CoreBinding *out)
{
    GcProgram *p = lookup(program);
    if (!gc_context(ctx) || !program || !p || !gc_buffer(out, 4)) {
        return CONS32_DEVICE_INVALID;
    }
    GcBinding *b = find(0, BINDINGS, 0);
    if (!b) {
        gc_shortage(CORE_POOL, 1, 0);
        return CONS32_DEVICE_NO_SPACE;
    }
    memset(b, 0, sizeof(*b));
    b->id = gc_gen();
    if (!b->id) {
        gc_shortage(CORE_POOL, 1, 0);
        return CONS32_DEVICE_NO_SPACE;
    }
    b->program = p;
    b->uniform[18] = 65536;
    b->uniform[21] = 65536;
    p->refs++;
    *out = b->id;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus core_drop_binding(CoreContext ctx, CoreBinding id)
{
    GcBinding *b = editable(ctx, id);
    if (!b) {
        return CONS32_DEVICE_INVALID;
    }
    if (b->refs) {
        return CONS32_DEVICE_BUSY;
    }
    b->program->refs--;
    b->id = 0;
    return CONS32_DEVICE_OK;
}

void gc_retain(CoreBinding id)
{
    GcBinding *b = gc_binding(id);
    if (b) {
        b->refs++;
    }
}

void gc_unretain(CoreBinding id)
{
    GcBinding *b = gc_binding(id);
    if (b && b->refs) {
        b->refs--;
    }
}

Cons32DeviceStatus gc_capture(CoreBinding id, CoreBinding *out)
{
    GcBinding *b = gc_binding(id);
    GcBinding *copy = find(BINDINGS, BINDINGS + CAPTURES, 0);
    if (!b) {
        return CONS32_DEVICE_INVALID;
    }
    if (!copy) {
        gc_shortage(CORE_POOL, 1, 0);
        return CONS32_DEVICE_NO_SPACE;
    }
    *copy = *b;
    copy->id = gc_gen();
    if (!copy->id) {
        gc_shortage(CORE_POOL, 1, 0);
        return CONS32_DEVICE_NO_SPACE;
    }
    copy->program->refs++;
    *out = copy->id;
    return CONS32_DEVICE_OK;
}

void gc_uncapture(CoreBinding id)
{
    GcBinding *copy = find(BINDINGS, BINDINGS + CAPTURES, id);
    if (copy && id) {
        copy->program->refs--;
        copy->id = 0;
    }
}

static bool matches(uint32_t type, CoreView view)
{
    CoreSurface s;
    if (!gc_view(view, &s)) {
        return false;
    }
    if (type == GC_MAP) {
        return s.space == CORE_MAP;
    }
    if (type == GC_NUMERIC) {
        return s.space == CORE_INPUT && s.bpp == 8 && (s.flags & CORE_MANAGED);
    }
    return s.space == CORE_INPUT && (s.bpp == 4 || (type != GC_TILE && s.bpp == 8));
}

Cons32DeviceStatus core_bind_surface(CoreContext ctx, CoreBinding id, uint32_t s, CoreView view)
{
    GcBinding *b = editable(ctx, id);
    if (!b || s >= 8 || !matches(b->program->samples[s], view)) {
        return CONS32_DEVICE_INVALID;
    }
    b->surfaces[s] = view;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus core_bind_uniform(CoreContext ctx, CoreBinding id, uint32_t u, uint32_t value)
{
    GcBinding *b = editable(ctx, id);
    if (!b || u >= 28) {
        return CONS32_DEVICE_INVALID;
    }
    b->uniform[u] = value;
    b->assigned |= 1u << u;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus core_bind_remap(CoreContext ctx, CoreBinding id, uint32_t t,
                                   const uint8_t *indices)
{
    GcBinding *b = editable(ctx, id);
    if (!b || t >= 4 || !gc_bytes(indices, 256)) {
        return CONS32_DEVICE_INVALID;
    }
    b->lookup[t] = 0;
    memcpy(b->remap[t], indices, 256);
    b->tables |= 1u << t;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus core_bind_table(CoreContext ctx, CoreBinding id, uint32_t t, CoreView source)
{
    GcBinding *b = editable(ctx, id);
    CoreSurface s;
    if (!b || t >= 4 || !gc_view(source, &s) || s.space != CORE_VRAM || s.bpp != 8 ||
        s.role || (s.offset & 3) || s.width < 256) {
        return CONS32_DEVICE_INVALID;
    }
    Cons32DeviceStatus status = g2_driver_pp_check(4);
    if (status == CONS32_DEVICE_OK) {
        b->lookup[t] = source;
        b->tables |= 1u << t;
    }
    return gc_result(status);
}

Cons32DeviceStatus core_bind_rows(CoreContext ctx, CoreBinding id, CoreView rows, uint32_t first,
                                  uint32_t count)
{
    GcBinding *b = editable(ctx, id);
    CoreSurface s;
    if (!b || first >= 28 || count > 8 || first + count > 28) {
        return CONS32_DEVICE_INVALID;
    }
    if (count) {
        if (!gc_view(rows, &s) || s.space != CORE_INPUT || (s.width * s.bpp + 7) / 8 < count * 4) {
            return CONS32_DEVICE_INVALID;
        }
    } else if (rows || first) {
        return CONS32_DEVICE_INVALID;
    }
    b->rows = rows;
    b->first = first;
    b->count = count;
    return CONS32_DEVICE_OK;
}

bool gc_ready(const GcBinding *b, const GcSceneInputs *inputs)
{
    if (!b || (b->tables & b->program->tables) != b->program->tables) {
        return false;
    }
    if (inputs && (b->program->numerical || (b->assigned >> 16) || b->first + b->count > 16)) {
        return false;
    }
    CoreSurface rows;
    for (uint32_t i = 0, mask = b->program->tables; mask; i++, mask >>= 1) {
        if ((mask & 1u) && b->lookup[i] && !gc_view(b->lookup[i], &rows)) {
            return false;
        }
    }
    if (b->rows && !gc_view(b->rows, &rows)) {
        return false;
    }
    /* Scene overrides reserve S0..S2 even for a program that omits them. */
    uint32_t end = b->program->sample_end;
    if (inputs && end < 3) {
        end = 3;
    }
    for (uint32_t i = 0; i < end; i++) {
        CoreView v = b->surfaces[i];
        if (inputs && i < 3) {
            if (v) {
                return false;
            }
            v = inputs->surfaces[i];
        }
        uint32_t type = b->program->samples[i];
        if (type && !matches(type, v)) {
            return false;
        }
    }
    return true;
}

Cons32DeviceStatus gc_override(CoreContext ctx, CoreBinding binding, const GcSceneInputs *inputs)
{
    if (!editable(ctx, binding) || !gc_ready(gc_binding(binding), inputs)) {
        return CONS32_DEVICE_INVALID;
    }
    return CONS32_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
