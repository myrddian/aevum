/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "internal.h"
#include <cons32_block.h>
#include <cons32_g2_driver.h>

/* Bound each guard by the same data volume as a single asset chunk. Limit
 * narrow rectangles separately to bound row setup with interrupts masked. */
static uint32_t batch_rows(uint32_t width)
{
    /* Divide the fixed budget at compile time. Variable division is a
     * microcode loop on CONS-32, even when we only need two rows. */
    const uint32_t cells = CONS32_GFX2_UPLOAD_CHUNK / sizeof(uint32_t);
    if (width > cells / 4u) {
        return width > cells / 3u ? 2u : 3u;
    }
    if (width <= cells / 8u) {
        return 8u;
    }
    if (width > cells / 6u) {
        return width > cells / 5u ? 4u : 5u;
    }
    return width > cells / 7u ? 6u : 7u;
}

/* The source and destination may overlap vertically. Move whole rows in
 * dependency order. Never use MOVER on an overlapping rectangle. */
static Cons32DeviceStatus move_rows(volatile uint32_t *dst, const uint32_t *src, int32_t step,
                                    uint32_t count, uint32_t rows)
{
    Cons32DeviceStatus status = CONS32_DEVICE_OK;
    uint32_t batch = batch_rows(count);
    while (rows) {
        uint32_t n = rows < batch ? rows : batch;
        uint32_t enabled = g2_guard_begin(&status);
        while (!status && n--) {
            if (__builtin_movew(dst, src, count)) {
                status = CONS32_DEVICE_REFUSED;
                break;
            }
            if (--rows) {
                dst += step;
                src += step;
            }
        }
        g2_guard_end(enabled);
        if (status) {
            break;
        }
    }
    return status;
}

/* Rebuild the descriptor before each guard. MOVER updates its progress
 * fields in place and leaves them at the start of its final chunk. */
static Cons32DeviceStatus write_rows(volatile uint32_t *dst, const uint32_t *src, uint32_t stride,
                                     uint32_t count, uint32_t rows)
{
    Cons32DeviceStatus status = CONS32_DEVICE_OK;
    uint32_t batch = batch_rows(count);
    while (rows) {
        uint32_t n = rows < batch ? rows : batch;
        Cons32Rect rect;
        cons32_rect_set(&rect, (void *)dst, src, CONS32_GLYPH_COLUMNS * 4u, stride * 4u, count * 4u,
                        n);
        uint32_t enabled = g2_guard_begin(&status);
        if (!status && cons32_copy_rect(&rect)) {
            status = CONS32_DEVICE_REFUSED;
        }
        g2_guard_end(enabled);
        rows -= n;
        if (status || !rows) {
            break;
        }
        dst += n * CONS32_GLYPH_COLUMNS;
        src += n * stride;
    }
    return status;
}

Cons32DeviceStatus g2_driver_glyph_rows(uint32_t x, uint32_t y, const uint32_t *cells,
                                        uint32_t stride, uint32_t count, uint32_t rows)
{
    /* A short cursor update often lives in data-stack homes, which MOVEW
     * cannot read directly. Keep the scalar path for those callers. */
    if (!gfx2_upload_direct((const uint8_t *)cells, ((rows - 1) * stride + count) * 4)) {
        return g2_glyph_rows(x, y, cells, stride, count, rows);
    }
    volatile uint32_t *dst = CONS32_GLYPH_MAP + y * CONS32_GLYPH_COLUMNS + x;
    if (rows == 1) {
        Cons32DeviceStatus status;
        uint32_t enabled = g2_guard_begin(&status);
        if (!status && __builtin_movew(dst, cells, count)) {
            status = CONS32_DEVICE_REFUSED;
        }
        g2_guard_end(enabled);
        return status;
    }
    return write_rows(dst, cells, stride, count, rows);
}

/* A repeated row with optional end caps. Keep the two end cells inside
 * the same guard as the interior, including the single-column case. */
Cons32DeviceStatus g2_driver_glyph_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                                        uint32_t cell, uint32_t edge)
{
    volatile uint32_t *dst = CONS32_GLYPH_MAP + y * CONS32_GLYPH_COLUMNS + x;
    uint32_t batch = batch_rows(w);
    Cons32DeviceStatus status = CONS32_DEVICE_OK;
    while (h) {
        uint32_t n = h < batch ? h : batch;
        uint32_t enabled = g2_guard_begin(&status);
        while (!status && n--) {
            dst[0] = edge;
            if (w > 2 && __builtin_fillw(dst + 1, cell, w - 2)) {
                status = CONS32_DEVICE_REFUSED;
                break;
            }
            if (w > 1) {
                dst[w - 1] = edge;
            }
            if (--h) {
                dst += CONS32_GLYPH_COLUMNS;
            }
        }
        g2_guard_end(enabled);
        if (status) {
            break;
        }
    }
    return status;
}

Cons32DeviceStatus g2_driver_glyph_move(uint32_t dx, uint32_t dy, uint32_t sx, uint32_t sy,
                                        uint32_t w, uint32_t h)
{
    int32_t step = CONS32_GLYPH_COLUMNS;
    if (dy > sy) {
        step = -step;
        dy += h - 1;
        sy += h - 1;
    }
    volatile uint32_t *dst = CONS32_GLYPH_MAP + dy * CONS32_GLYPH_COLUMNS + dx;
    const uint32_t *src = (const uint32_t *)CONS32_GLYPH_MAP + sy * CONS32_GLYPH_COLUMNS + sx;
    return move_rows(dst, src, step, w, h);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
