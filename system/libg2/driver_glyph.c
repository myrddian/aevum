/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "internal.h"
#include "../include/address_limit.h"
#include <aevum_block.h>
#include <aevum_g2_driver.h>

/* Bound each guard by the same data volume as a single asset chunk. Limit
 * narrow rectangles separately to bound row setup with interrupts masked. */
static uint32_t batch_rows(uint32_t width)
{
    /* Divide the fixed budget at compile time. Variable division is a
     * microcode loop on AEVUM, even when we only need two rows. */
    const uint32_t cells = AEVUM_GFX2_UPLOAD_CHUNK / sizeof(uint32_t);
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

/* The fast path accepts only resident RAM. Zero means no cell was
 * touched, so a crossing or paged-out row can use the regular guard. */
static AevumDeviceStatus packed_rows(uint32_t x, uint32_t y, const uint32_t *src,
                                      uint32_t stride, uint32_t w, uint32_t h)
{
    uint32_t batch = batch_rows(w);
    AevumDeviceStatus status = g2_access();
    while (!status && h) {
        uint32_t n = h < batch ? h : batch;
        uint32_t d[2] = {(uint32_t)src, stride};
        uint32_t pos = x | (y << 8) | (n << 16) | ((w - 1u) << 24);
        int32_t done = DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_GLYPH_ROWS, pos, (uint32_t)d, g2_state.epoch);
        if (done == AEVUM_DEVICE_REFUSED) {
            return done;
        }
        if (done != 1) {
            uint32_t enabled = g2_guard_begin(&status);
            for (uint32_t i = 0; !status && i < n; i++) {
                if (__builtin_movew(AEVUM_GLYPH_MAP + (y + i) * 128u + x, src + i * stride, w)) {
                    status = AEVUM_DEVICE_REFUSED;
                }
            }
            g2_guard_end(enabled);
        }
        h -= n;
        y += n;
        if (h) {
            src += n * stride;
        }
    }
    return status;
}

/* The source and destination may overlap vertically. Move whole rows in
 * dependency order. Never use MOVER on an overlapping rectangle. */
static AevumDeviceStatus move_rows(volatile uint32_t *dst, const uint32_t *src, int32_t step,
                                    int32_t stride, uint32_t count, uint32_t rows)
{
    AevumDeviceStatus status = AEVUM_DEVICE_OK;
    uint32_t batch = batch_rows(count);
    while (rows) {
        uint32_t n = rows < batch ? rows : batch;
        uint32_t enabled = g2_guard_begin(&status);
        while (!status && n--) {
            if (__builtin_movew(dst, src, count)) {
                status = AEVUM_DEVICE_REFUSED;
                break;
            }
            if (--rows) {
                dst += step;
                src += stride;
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
static AevumDeviceStatus write_rows(volatile uint32_t *dst, const uint32_t *src, uint32_t stride,
                                     uint32_t count, uint32_t rows)
{
    AevumDeviceStatus status = AEVUM_DEVICE_OK;
    uint32_t batch = batch_rows(count);
    while (rows) {
        uint32_t n = rows < batch ? rows : batch;
        AevumRect rect;
        aevum_rect_set(&rect, (void *)dst, src, AEVUM_GLYPH_COLUMNS * 4u, stride * 4u, count * 4u,
                        n);
        uint32_t enabled = g2_guard_begin(&status);
        if (!status && aevum_copy_rect(&rect)) {
            status = AEVUM_DEVICE_REFUSED;
        }
        g2_guard_end(enabled);
        rows -= n;
        if (status || !rows) {
            break;
        }
        dst += n * AEVUM_GLYPH_COLUMNS;
        src += n * stride;
    }
    return status;
}

/* Preserve the driver's per-span hooks and epoch checks. The kernel
 * checks the epoch again after it has copied the caller's cells. */
static AevumDeviceStatus glyph_column(uint32_t x, uint32_t y, uint32_t rows, uint32_t src, uint32_t op)
{
    if (!g2_state.probe && !g2_state.probe_before) {
        AevumDeviceStatus status = g2_access();
        uint32_t pos = x | (y << 8) | (rows << 16);
        return status ? status : DriverRequest(DRIVER_GRAPHICS, op, pos, src, g2_state.epoch);
    }
    while (rows) {
        uint32_t n = rows > 8 ? 8 : rows;
        AevumDeviceStatus status;
        uint32_t enabled = g2_guard_begin(&status);

        if (!status) {
            status = DriverRequest(DRIVER_GRAPHICS, op, x | (y << 8) | (n << 16), src, g2_state.epoch);
        }
        g2_guard_end(enabled);
        if (status) {
            return status;
        }
        if (op == GFX_REQUEST_GLYPH_COLUMN) {
            src += n * 4u;
        }
        rows -= n;
        y += n;
    }
    return AEVUM_DEVICE_OK;
}

/* The calls below write the glyph map directly, so they check first that the device has one. */
static AevumDeviceStatus plane_access(void)
{
    AevumDeviceStatus status = g2_access();

    if (status == AEVUM_DEVICE_OK && g2_state.single_raster) {
        return AEVUM_DEVICE_FAULT_UNAVAILABLE;
    }
    return status;
}

AevumDeviceStatus g2_driver_glyph_rows(uint32_t x, uint32_t y, const uint32_t *cells,
                                        uint32_t stride, uint32_t count, uint32_t rows)
{
    AevumDeviceStatus plane = plane_access();
    if (plane != AEVUM_DEVICE_OK) {
        return plane;
    }
    /* A short cursor update often lives in data-stack homes, which MOVEW
     * cannot read directly. Keep the scalar path for those callers. */
    if (!gfx2_upload_direct((const uint8_t *)cells, ((rows - 1) * stride + count) * 4)) {
        return g2_glyph_rows(x, y, cells, stride, count, rows);
    }
    volatile uint32_t *dst = AEVUM_GLYPH_MAP + y * AEVUM_GLYPH_COLUMNS + x;
    if (rows == 1) {
        AevumDeviceStatus status;
        uint32_t enabled = g2_guard_begin(&status);
        if (!status && __builtin_movew(dst, cells, count)) {
            status = AEVUM_DEVICE_REFUSED;
        }
        g2_guard_end(enabled);
        return status;
    }
    if (program_limit() == 0xF0000000u && count == 1 && stride == 1) {
        return glyph_column(x, y, rows, (uint32_t)cells, GFX_REQUEST_GLYPH_COLUMN);
    }
    /* In a protected task MOVEW traps once per row. Avoid emulating
     * a rectangular descriptor one device access at a time. */
    if (program_limit() == 0xF0000000u) {
        if (!g2_state.probe && !g2_state.probe_before) {
            return packed_rows(x, y, cells, stride, count, rows);
        }
        return move_rows(dst, cells, AEVUM_GLYPH_COLUMNS, stride, count, rows);
    }
    return write_rows(dst, cells, stride, count, rows);
}

/* A repeated row with optional end caps. Keep the two end cells inside
 * the same guard as the interior, including the single-column case. */
AevumDeviceStatus g2_driver_glyph_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                                        uint32_t cell, uint32_t edge)
{
    AevumDeviceStatus plane = plane_access();
    if (plane != AEVUM_DEVICE_OK) {
        return plane;
    }
    volatile uint32_t *dst = AEVUM_GLYPH_MAP + y * AEVUM_GLYPH_COLUMNS + x;
    if (h > 1 && cell == edge && !g2_state.probe && !g2_state.probe_before &&
        program_limit() == 0xF0000000u) {
        /* Each kernel batch checks the epoch and bounds the IRQ-off work. */
        uint32_t pos = x | (y << 8) | (h << 16) | ((w - 1) << 24);
        AevumDeviceStatus owned = g2_access();
        return owned ? owned : DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_GLYPH_PAINT, pos, cell, g2_state.epoch);
    }
    if (w == 1 && h > 1 && program_limit() == 0xF0000000u) {
        return glyph_column(x, y, h, edge, GFX_REQUEST_GLYPH_PAINT);
    }
    /* Build the capped row once instead of trapping twice for its ends
     * on every repetition. The session has one writer. */
    static uint32_t capped[AEVUM_GLYPH_COLUMNS];
    bool repeat = cell != edge && h > 1 && program_limit() == 0xF0000000u;
    if (repeat) {
        __builtin_fillw(capped, cell, w);
        capped[0] = edge;
        capped[w - 1] = edge;
        if (!g2_state.probe && !g2_state.probe_before) {
            return packed_rows(x, y, capped, 0, w, h);
        }
    }
    uint32_t batch = batch_rows(w);
    AevumDeviceStatus status = AEVUM_DEVICE_OK;
    while (h) {
        uint32_t n = h < batch ? h : batch;
        uint32_t enabled = g2_guard_begin(&status);
        while (!status && n--) {
            if (repeat) {
                if (__builtin_movew(dst, capped, w)) {
                    status = AEVUM_DEVICE_REFUSED;
                    break;
                }
            } else if (cell == edge) {
                if (__builtin_fillw(dst, cell, w)) {
                    status = AEVUM_DEVICE_REFUSED;
                    break;
                }
            } else {
                dst[0] = edge;
                if (w > 2 && __builtin_fillw(dst + 1, cell, w - 2)) {
                    status = AEVUM_DEVICE_REFUSED;
                    break;
                }
                if (w > 1) {
                    dst[w - 1] = edge;
                }
            }
            if (--h) {
                dst += AEVUM_GLYPH_COLUMNS;
            }
        }
        g2_guard_end(enabled);
        if (status) {
            break;
        }
    }
    return status;
}

AevumDeviceStatus g2_driver_glyph_move(uint32_t dx, uint32_t dy, uint32_t sx, uint32_t sy,
                                        uint32_t w, uint32_t h)
{
    AevumDeviceStatus plane = plane_access();
    if (plane != AEVUM_DEVICE_OK) {
        return plane;
    }
    int32_t step = AEVUM_GLYPH_COLUMNS;
    if (dy > sy) {
        step = -step;
        dy += h - 1;
        sy += h - 1;
    }
    volatile uint32_t *dst = AEVUM_GLYPH_MAP + dy * AEVUM_GLYPH_COLUMNS + dx;
    const uint32_t *src = (const uint32_t *)AEVUM_GLYPH_MAP + sy * AEVUM_GLYPH_COLUMNS + sx;
    return move_rows(dst, src, step, step, w, h);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
