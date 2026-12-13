/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "transfer.h"

#define GC_LINE 0x37u

typedef struct {
    uint32_t x, y, sx, sy, width, height;
} Clip;

/* Count halfword transfers at the actual row parities. Storage starts word-aligned,
 * but an odd subview offset or stride changes the cost of an even number of bytes. */
uint32_t gc_transfers(uint32_t offset, uint32_t stride, uint32_t width, uint32_t height)
{
    uint32_t pairs = ((width + 1) >> 1) * height;
    if (!(width & 1u)) {
        uint32_t odd = offset & 1u;
        pairs += (stride & 1u) ? (height + odd) >> 1 : height * odd;
    }
    return pairs;
}

Cons32DeviceStatus gc_record_transfer(uint32_t op, CoreView dst, CoreView src, GcTransfer *t)
{
    GcMark mark;
    gc_mark(&mark);
    if (!gc_charge(1, t->edges, t->bytes)) {
        gc_rollback(&mark);
        return CONS32_DEVICE_NO_SPACE;
    }
    t->words[0] = src ? gc_surface(src, 0) : 0;
    t->words[1] = gc_surface(dst, op != 0x30u);
    if (!t->words[1] || (src && !t->words[0])) {
        gc_rollback(&mark);
        return CONS32_DEVICE_NO_SPACE;
    }
    uint32_t slot = gc_slot(t->words, 10);
    uint32_t command = (op << 24) | slot;
    if (!slot || !gc_words(&command, 1)) {
        gc_rollback(&mark);
        return CONS32_DEVICE_NO_SPACE;
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus gc_line(CoreView dst, uint32_t start, uint32_t end, uint32_t color,
                           uint32_t logic, uint32_t steps, uint32_t drawn)
{
    GcTransfer t = {0};
    t.words[3] = start;
    t.words[7] = color;
    t.words[8] = logic;
    t.words[9] = end;
    t.bytes = logic ? 2 * drawn : drawn;
    t.edges = 33 + (steps - drawn) + 2 * t.bytes;
    return gc_record_transfer(GC_LINE, dst, 0, &t);
}

static bool coordinate(int32_t value)
{
    return value >= -32768 && value <= 32767;
}

static bool validate(const GcRectangle *r, CoreSurface *dst, CoreSurface *src)
{
    if (!gc_view(r->dst, dst) || dst->space != CORE_VRAM || dst->bpp != 8 ||
        (dst->flags & CORE_READ_ONLY) || dst->role > CORE_SCENE_BACK || !coordinate(r->x) ||
        !coordinate(r->y) || !coordinate(r->rect.x) || !coordinate(r->rect.y) ||
        (uint32_t)r->rect.w > 65535 || (uint32_t)r->rect.h > 65535 || r->color > 255) {
        return false;
    }
    if (r->op == GC_FILL) {
        /* Both origins and extents coincide for the joint clip. */
        *src = *dst;
        return r->mode <= 3;
    }
    if (!gc_view(r->src, src) || src->space != CORE_VRAM) {
        return false;
    }
    if (r->op == GC_EXPAND) {
        return src->bpp == 1;
    }
    return src->bpp == 8 && r->mode <= 3;
}

static int32_t minimum(int32_t a, int32_t b)
{
    return a < b ? a : b;
}

/* Intersect in rectangle coordinates first. Clipping a destination at the left
 * or top moves the source by the very same distance, even for packed masks. */
static bool intersect(const GcRectangle *r, const CoreSurface *dst, const CoreSurface *src, Clip *c)
{
    int32_t left = -minimum(0, minimum(r->x, r->rect.x));
    int32_t top = -minimum(0, minimum(r->y, r->rect.y));
    int32_t right = minimum(r->rect.w, (int32_t)dst->width - r->x);
    int32_t bottom = minimum(r->rect.h, (int32_t)dst->height - r->y);
    right = minimum(right, (int32_t)src->width - r->rect.x);
    bottom = minimum(bottom, (int32_t)src->height - r->rect.y);
    if (right <= left || bottom <= top) {
        return false;
    }
    c->x = (uint32_t)(r->x + left);
    c->y = (uint32_t)(r->y + top);
    c->sx = (uint32_t)(r->rect.x + left);
    c->sy = (uint32_t)(r->rect.y + top);
    c->width = (uint32_t)(right - left);
    c->height = (uint32_t)(bottom - top);
    return true;
}

/* The pre-pass compares intervals including intervening row padding. Only COPY
 * and KEY with equal strides support overlap. Each display role is independent. */
static bool resolve(const GcRectangle *r, const CoreSurface *dst, const CoreSurface *src,
                    const Clip *c, GcTransfer *t)
{
    uint32_t start = dst->offset + c->y * dst->stride + c->x;
    uint32_t passes = (r->mode & 3u) ? 2 : 1;
    uint32_t transfers = passes * gc_transfers(start, dst->stride, c->width, c->height);
    uint32_t width = 0;
    if (r->src) {
        bool bits = r->op == GC_EXPAND;
        width = bits ? ((c->sx & 7u) + c->width + 7) >> 3 : c->width;
        uint32_t first = src->offset + c->sy * src->stride + (bits ? c->sx >> 3 : c->sx);
        if ((bits || src->stride != dst->stride) && src->role == dst->role &&
            gc_resource(r->src) == gc_resource(r->dst) &&
            first < start + (c->height - 1) * dst->stride + c->width &&
            start < first + (c->height - 1) * src->stride + width) {
            return false;
        }
        transfers += gc_transfers(first, src->stride, width, c->height);
        t->words[2] = c->sx | (c->sy << 16);
    }
    t->words[3] = c->x | (c->y << 16);
    t->words[6] = c->width | (c->height << 16);
    t->words[7] = r->color;
    t->words[8] = r->mode;
    t->edges = 33 + 8 * c->height + 2 * transfers;
    t->bytes = (width + passes * c->width) * c->height;
    return true;
}

Cons32DeviceStatus gc_rectangle(CoreFrame *frame, const GcRectangle *r)
{
    CoreSurface dst, src;
    Clip c;
    if (!gc_frame(frame) || gc_in_bands() || !validate(r, &dst, &src)) {
        return CONS32_DEVICE_INVALID;
    }
    if (!intersect(r, &dst, &src, &c)) {
        return CONS32_DEVICE_OK;
    }
    GcTransfer t = {0};
    if (!resolve(r, &dst, &src, &c, &t)) {
        return CONS32_DEVICE_INVALID;
    }
    return gc_record_transfer(r->op, r->dst, r->src, &t);
}

Cons32DeviceStatus gc_expand(CoreFrame *frame, CoreView dst, int32_t x, int32_t y, CoreView src,
                             CoreRect rect, CoreInk ink)
{
    if (ink.bg > 255 || ink.opaque > 1 || ink.logic > 3) {
        return CONS32_DEVICE_INVALID;
    }
    uint32_t mode = ink.logic | (ink.bg << 8) | (ink.opaque ? 0u : 0x10000u);
    GcRectangle r = {dst, src, x, y, rect, GC_EXPAND, ink.fg, mode};
    return gc_rectangle(frame, &r);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
