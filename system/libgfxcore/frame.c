/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "pixel.h"
#include "storage.h"

#include <string.h>

#define COMMAND_MAX 4096u

Cons32DeviceStatus gc_open_draft(CoreContext ctx, CoreFrame *frame)
{
    if (!gc_context(ctx) || !gc_buffer(frame, sizeof(*frame))) {
        return CONS32_DEVICE_INVALID;
    }
    if (gc_state.lost) {
        return CONS32_DEVICE_LOST;
    }
    if (gc_state.token) {
        return CONS32_DEVICE_BUSY;
    }
    gc_state.token = gc_gen();
    if (!gc_state.token) {
        return CONS32_DEVICE_NO_SPACE;
    }
    memset(&gc_state.status, 0, sizeof(gc_state.status));
    memset(&gc_state.draft, 0, sizeof(gc_state.draft));
    gc_state.draft.commands = 1;
    gc_state.draft.edges = 64u + 4096u + 1u; /* frame setup, latency and END */
    frame->token = gc_state.token;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus core_begin(CoreContext ctx, CoreFrame *frame)
{
    Cons32DeviceStatus status = gc_open_draft(ctx, frame);
    if (status == CONS32_DEVICE_OK) {
        gc_new_draft();
    }
    return status;
}

void gc_mark(GcMark *mark)
{
    *mark = gc_state.draft;
}

static void trim_borrows(uint32_t count)
{
    while (gc_state.draft.borrows > count) {
        CoreView id = gc_state.borrowed[--gc_state.draft.borrows];
        gc_lookup(id)->id = 0;
    }
}

void gc_rollback(const GcMark *mark)
{
    trim_borrows(mark->borrows);
    gc_state.draft = *mark;
}

/* Account for replay, the fixed frame charge and one rounding of all VRAM traffic.
 * Never let a rejected operation change the remaining budget. */
bool gc_charge(uint32_t commands, uint32_t edges, uint32_t bytes)
{
    GcMark *d = &gc_state.draft;
    if (commands > COMMAND_MAX - d->commands) {
        return gc_shortage(CORE_COMMAND, commands, COMMAND_MAX - d->commands);
    }
    uint32_t available = GC_COST_MAX - d->edges - (d->bytes + 7u) / 8u;
    uint32_t extra = bytes / 8u + ((bytes % 8u) != 0);
    if (edges > GC_COST_MAX || extra > GC_COST_MAX ||
        d->edges + edges + (d->bytes + bytes + 7u) / 8u > GC_COST_MAX) {
        return gc_shortage(CORE_COST, edges > UINT32_MAX - extra ? UINT32_MAX : edges + extra,
                           available);
    }
    d->commands += commands;
    d->edges += edges;
    d->bytes += bytes;
    return true;
}

bool gc_words(const uint32_t *words, uint32_t count)
{
    uint32_t used = gc_state.draft.words;
    uint32_t room = GC_LIST - 1u - used;
    if (gc_in_bands() && room) {
        room--;
    }
    if (count > room) {
        return gc_shortage(CORE_LIST, count, room);
    }
    memcpy(gc_state.bank.list + used, words, 4u * count);
    gc_state.draft.words += count;
    return true;
}

/* One consecutive reservation, including full programs and four-slot remaps. */
uint32_t gc_slot(const uint32_t *words, uint32_t count)
{
    if (!count || count > 512u) {
        return 0;
    }
    uint32_t slots = (count + 15u) / 16u;
    uint32_t used = gc_state.draft.slots;
    if (slots > GC_DESCRIPTORS - used) {
        gc_shortage(CORE_DESCRIPTOR, slots, GC_DESCRIPTORS - used);
        return 0;
    }
    uint32_t first = 32u + used;
    for (uint32_t i = first; count; i++) {
        uint32_t n = count > 16u ? 16u : count;
        memcpy(gc_state.bank.data[i], words, 4u * n);
        gc_state.bank.length[i] = (uint8_t)n;
        count -= n;
        words += n;
    }
    gc_state.draft.slots += slots;
    return first;
}

/* Share program and remap data across draws. Rollback truncates the index
 * along with the slot range. Editable uniforms keep stable slot positions. */
uint32_t gc_constant(const uint32_t *words, uint32_t count)
{
    uint8_t *slots = gc_state.constant_slots;
    uint16_t *lengths = gc_state.lengths;
    uint32_t n = gc_state.draft.constants;
    for (uint32_t i = 0; i < n; i++) {
        if (lengths[i] == count && !memcmp(gc_state.bank.data + slots[i], words, count * 4u)) {
            return slots[i];
        }
    }
    uint32_t slot = gc_slot(words, count);
    if (slot) {
        slots[n] = (uint8_t)slot;
        lengths[n] = (uint16_t)count;
        gc_state.draft.constants++;
    }
    return slot;
}

static uint32_t install(CoreView id, const CoreSurface *s)
{
    uint32_t slot = gc_state.draft.surfaces;
    if (slot == GC_SURFACES) {
        gc_shortage(CORE_SURFACE, 1, 0);
        return 0;
    }
    slot++;
    gc_state.draft.surfaces = slot;
    gc_state.surface[slot] = id;
    uint32_t *words = gc_state.bank.data[slot];
    uint32_t format = s->bpp == 8u ? 3u : s->bpp == 4u ? 2u : 0u;
    words[0] = s->offset;
    if (!s->role) {
        words[0] += gc_allocation(gc_resource(id))->base;
    }
    words[1] = s->width | (s->height << 16);
    words[2] = s->stride;
    words[3] =
        0x80000000u | (s->role << 12) | ((s->flags & CORE_WRAP) << 8) | (s->space << 4) | format;
    if (s->flags & CORE_MANAGED) {
        words[3] |= CONS32_G2_MANAGED;
    }
    gc_state.bank.length[slot] = 4;
    return slot;
}

uint32_t gc_surface(CoreView id, uint32_t write)
{
    GcView *v = gc_lookup(id);
    if (!v || (write && (v->surface.flags & CORE_READ_ONLY))) {
        return 0;
    }
    if (write && v->surface.role) {
        gc_state.draft.flips |= v->surface.role == CORE_RASTER_BACK ? CONS32_G2_RAW_FLIP_RASTER
                                                                    : CONS32_G2_RAW_FLIP_SCENE;
    }
    for (uint32_t i = 1; i <= gc_state.draft.surfaces; i++) {
        if (gc_state.surface[i] == id) {
            return i;
        }
    }
    return install(id, &v->surface);
}

bool gc_hook(GcHook fn, uint32_t id)
{
    for (uint32_t i = 0; i < gc_state.draft.hooks; i++) {
        GcNotice *notice = &gc_state.notice[i];
        if (notice->callback == fn && notice->id == id) {
            return true;
        }
    }
    if (gc_state.draft.hooks == GC_HOOKS) {
        return gc_shortage(CORE_POOL, 1, 0);
    }
    GcNotice *notice = &gc_state.notice[gc_state.draft.hooks++];
    notice->callback = fn;
    notice->id = id;
    return true;
}

static void pin(CoreView id, CoreFence fence)
{
    GcView *v = gc_lookup(id);
    if (v->resource) {
        gc_allocation(v->resource)->last = fence;
    }
    v->last = fence;
}

void gc_retire(CoreFence fence)
{
    if (!gc_state.token) {
        return;
    }
    if (fence) {
        for (uint32_t i = 1; i <= gc_state.draft.surfaces; i++) {
            pin(gc_state.surface[i], fence);
        }
        for (uint32_t i = 0; i < gc_state.draft.borrows; i++) {
            pin(gc_state.borrowed[i], fence);
        }
        for (uint32_t i = 0; i < gc_state.draft.uploads; i++) {
            gc_allocation(gc_state.upload[i].resource)->last = fence;
        }
    }
    for (uint32_t i = 0; i < gc_state.draft.hooks; i++) {
        GcNotice *notice = &gc_state.notice[i];
        notice->callback(notice->id, fence);
    }
    trim_borrows(0);
    gc_pp_finish();
    gc_state.job = 0;
    gc_state.token = 0;
}

Cons32DeviceStatus core_discard(CoreFrame *frame)
{
    if (!gc_frame(frame)) {
        return CONS32_DEVICE_INVALID;
    }
    gc_retire(0);
    frame->token = 0;
    return CONS32_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
