/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "storage.h"

#define SIDE_MAX 4096u

static GcView views[GC_VIEWS];
static uint32_t generation;

GcView *gc_lookup(CoreView id)
{
    GcView *v = &views[id & (GC_VIEWS - 1u)];
    return id && v->id == id ? v : NULL;
}

bool gc_view(CoreView id, CoreSurface *out)
{
    GcView *v = gc_lookup(id);
    if (!v) {
        return false;
    }
    *out = v->surface;
    return true;
}

CoreResource gc_resource(CoreView id)
{
    GcView *v = gc_lookup(id);
    return v ? v->resource : 0;
}

void gc_drop_views(CoreResource resource)
{
    for (uint32_t i = 0; i < GC_VIEWS; i++) {
        if (!resource || views[i].resource == resource) {
            views[i].id = 0;
        }
    }
}

static CoreView insert(CoreResource resource, const CoreSurface *s, CoreView parent, bool borrowed)
{
    uint32_t i = 0;
    while (i < GC_VIEWS && views[i].id) {
        i++;
    }
    if (i == GC_VIEWS || generation == 0x3fffffu) {
        gc_shortage(CORE_POOL, 1, 0);
        return 0;
    }
    GcView *v = &views[i];
    generation++;
    v->id = 0x20000000u | generation * GC_VIEWS | i;
    v->parent = parent;
    v->resource = resource;
    v->surface = *s;
    v->last = 0;
    v->borrowed = borrowed;
    return v->id;
}

static Cons32DeviceStatus publish(CoreView *out, CoreView id)
{
    if (!id) {
        return CONS32_DEVICE_NO_SPACE;
    }
    *out = id;
    return CONS32_DEVICE_OK;
}

static bool fits(const GcAllocation *a, const CoreSurface *s)
{
    bool managed = (s->flags & CORE_MANAGED) != 0;
    if (managed && (s->space != CORE_INPUT && s->space != CORE_MAP)) {
        return false;
    }
    if (!s->width || !s->height || s->width > SIDE_MAX || s->height > SIDE_MAX ||
        (s->bpp != 1 && s->bpp != 4 && s->bpp != 8) || s->role ||
        (managed ? CORE_VRAM : s->space) != a->space ||
        (s->flags & ~(CORE_WRAP | CORE_READ_ONLY | CORE_MANAGED)) || s->offset >= a->bytes) {
        return false;
    }
    uint32_t row = (s->width * s->bpp + 7u) / 8u;
    uint32_t room = a->bytes - s->offset;
    return s->stride >= row && room >= row &&
           (s->height == 1u || s->stride <= (room - row) / (s->height - 1u));
}

Cons32DeviceStatus core_view(CoreContext ctx, CoreResource resource, const CoreSurface *surface,
                             CoreView *out)
{
    GcAllocation *a = gc_allocation(resource);
    if (!gc_context(ctx) || !gc_buffer(surface, sizeof(*surface)) ||
        !gc_buffer(out, sizeof(*out)) || !a || !fits(a, surface)) {
        return CONS32_DEVICE_INVALID;
    }
    if (gc_state.lost) {
        return CONS32_DEVICE_LOST;
    }
    return publish(out, insert(resource, surface, 0, false));
}

Cons32DeviceStatus core_view_info(CoreContext ctx, CoreView view, CoreSurface *out)
{
    if (!gc_context(ctx) || !gc_buffer(out, sizeof(*out)) || !gc_view(view, out)) {
        return CONS32_DEVICE_INVALID;
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus core_backbuffer(CoreContext ctx, uint32_t role, CoreView *out)
{
    if (!gc_context(ctx) || !gc_buffer(out, sizeof(*out)) || role < CORE_RASTER_BACK ||
        role > CORE_SCENE_FRONT) {
        return CONS32_DEVICE_INVALID;
    }
    if (gc_state.lost) {
        return CONS32_DEVICE_LOST;
    }
    bool scene = role == CORE_SCENE_BACK || role == CORE_SCENE_FRONT;
    CoreSurface s = {0};
    s.width = scene ? 640u : gc_state.caps.width;
    s.height = scene ? 480u : gc_state.caps.height;
    s.stride = s.width;
    s.bpp = 8;
    s.flags = role >= CORE_RASTER_FRONT ? CORE_READ_ONLY : 0;
    s.role = role;
    return publish(out, insert(0, &s, 0, false));
}

static Cons32DeviceStatus region(CoreView parent, CoreRect r, bool borrowed, CoreView *out)
{
    GcView *v = gc_lookup(parent);
    if (!v || v->borrowed || r.x < 0 || r.y < 0 || r.w <= 0 || r.h <= 0) {
        return CONS32_DEVICE_INVALID;
    }
    CoreSurface s = v->surface;
    uint32_t x = (uint32_t)r.x;
    uint32_t y = (uint32_t)r.y;
    if (x >= s.width || y >= s.height || (uint32_t)r.w > s.width - x ||
        (uint32_t)r.h > s.height - y || ((x * s.bpp) & 7u)) {
        return CONS32_DEVICE_INVALID;
    }
    s.offset += y * s.stride + x * s.bpp / 8u;
    s.width = (uint32_t)r.w;
    s.height = (uint32_t)r.h;
    if (borrowed) {
        s.flags |= CORE_READ_ONLY;
    }
    return publish(out, insert(v->resource, &s, parent, borrowed));
}

Cons32DeviceStatus core_subview(CoreContext ctx, CoreView parent, CoreRect bounds, CoreView *out)
{
    if (!gc_context(ctx) || !gc_buffer(out, sizeof(*out))) {
        return CONS32_DEVICE_INVALID;
    }
    return region(parent, bounds, false, out);
}

CoreView gc_borrow(CoreView parent, CoreRect bounds)
{
    CoreView id;
    if (!gc_state.token || region(parent, bounds, true, &id) != CONS32_DEVICE_OK) {
        return 0;
    }
    gc_state.borrowed[gc_state.draft.borrows++] = id;
    return id;
}

Cons32DeviceStatus core_drop_view(CoreContext ctx, CoreView id)
{
    GcView *v = gc_lookup(id);
    if (!gc_context(ctx) || !v || v->borrowed) {
        return CONS32_DEVICE_INVALID;
    }
    for (uint32_t i = 0; i < GC_VIEWS; i++) {
        if (views[i].id && views[i].parent == id) {
            return CONS32_DEVICE_BUSY;
        }
    }
    for (uint32_t i = 1; gc_state.token && i <= gc_state.draft.surfaces; i++) {
        if (gc_state.surface[i] == id) {
            return CONS32_DEVICE_BUSY;
        }
    }
    Cons32DeviceStatus status = gc_poll(v->last);
    if (status == CONS32_DEVICE_OK) {
        v->id = 0;
    }
    return status;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
