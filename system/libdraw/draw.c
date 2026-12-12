/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include <cons32_draw.h>

#include "../libgfxcore/transfer.h"

Cons32DeviceStatus draw_fill(CoreFrame *frame, CoreView dst, CoreRect rect, uint32_t color,
                             uint32_t logic)
{
    GcRectangle r = {dst, 0, rect.x, rect.y, rect, GC_FILL, color, logic};
    return gc_rectangle(frame, &r);
}

Cons32DeviceStatus draw_copy(CoreFrame *frame, CoreView dst, int32_t x, int32_t y, CoreView src,
                             CoreRect rect, uint32_t logic)
{
    GcRectangle r = {dst, src, x, y, rect, GC_COPY, 0, logic};
    return gc_rectangle(frame, &r);
}

Cons32DeviceStatus draw_key(CoreFrame *frame, CoreView dst, int32_t x, int32_t y, CoreView src,
                            CoreRect rect, uint32_t key, uint32_t logic)
{
    GcRectangle r = {dst, src, x, y, rect, GC_KEY, key, logic};
    return gc_rectangle(frame, &r);
}

Cons32DeviceStatus draw_expand(CoreFrame *frame, CoreView dst, int32_t x, int32_t y, CoreView src,
                               CoreRect rect, CoreInk ink)
{
    return gc_expand(frame, dst, x, y, src, rect, ink);
}

/* A monotone axis has advanced floor((i * distance + bias) / major) at step i.
 * Invert that expression to clip the step interval without stepping through up
 * to 65,536 pixels. Ties round toward the larger coordinate (MMIO v11, Line).
 * Only positive k <= distance reaches the multiply, so k*major fits uint32_t. */
static uint32_t first_step(int32_t k, uint32_t distance, uint32_t major, bool negative)
{
    if (k <= 0) {
        return 0;
    }
    if ((uint32_t)k > distance) {
        return major + 1;
    }
    uint32_t bias = (major - (negative ? 1u : 0u)) / 2;
    return 1u + ((uint32_t)k * major - bias - 1u) / distance;
}

static uint32_t distance_between(int32_t a, int32_t b)
{
    return (uint32_t)(a < b ? b - a : a - b);
}

static void clip_steps(int32_t a, int32_t b, int32_t limit, uint32_t major, uint32_t *first,
                       uint32_t *end)
{
    if ((uint32_t)a < (uint32_t)limit && (uint32_t)b < (uint32_t)limit) {
        return;
    }
    uint32_t distance = distance_between(a, b);
    int32_t low = a > b ? a - limit + 1 : -a;
    uint32_t start = first_step(low, distance, major, a > b);
    uint32_t stop = first_step(low + limit, distance, major, a > b);
    if (*first < start) {
        *first = start;
    }
    if (*end > stop) {
        *end = stop;
    }
}

static bool valid_point(int32_t x, int32_t y)
{
    return x >= -32768 && x <= 32767 && y >= -32768 && y <= 32767;
}

static uint32_t point(int32_t x, int32_t y)
{
    return ((uint32_t)x & 0xffffu) | ((uint32_t)y << 16);
}

Cons32DeviceStatus draw_line(CoreFrame *frame, CoreView dst, int32_t x0, int32_t y0, int32_t x1,
                             int32_t y1, uint32_t color, uint32_t logic)
{
    CoreSurface surface;
    if (!gc_frame(frame) || gc_in_bands() || !gc_view(dst, &surface) ||
        surface.space != CORE_VRAM || surface.bpp != 8 || (surface.flags & CORE_READ_ONLY) ||
        surface.role > CORE_SCENE_BACK || !valid_point(x0, y0) || !valid_point(x1, y1) ||
        color > 255 || logic > 3) {
        return CONS32_DEVICE_INVALID;
    }
    uint32_t dx = distance_between(x0, x1);
    uint32_t dy = distance_between(y0, y1);
    uint32_t major = dx > dy ? dx : dy;
    uint32_t first = 0;
    uint32_t end = major + 1;
    clip_steps(x0, x1, (int32_t)surface.width, major, &first, &end);
    clip_steps(y0, y1, (int32_t)surface.height, major, &first, &end);
    if (first >= end) {
        return CONS32_DEVICE_OK;
    }
    /* Pass the original endpoints to preserve the device stepper's error term. */
    return gc_line(dst, point(x0, y0), point(x1, y1), color, logic, major + 1, end - first);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
