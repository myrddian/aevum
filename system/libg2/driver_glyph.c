/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "internal.h"
#include <cons32_g2_driver.h>

/* One guarded MOVEW per row, never more than the 128 map columns.
 * No row can straddle a handoff. The raw caller bounds both rectangles. */
static Cons32DeviceStatus copy_rows(volatile uint32_t *dst, const uint32_t *src, int32_t dst_step,
                                    int32_t src_step, uint32_t count, uint32_t rows)
{
    Cons32DeviceStatus status = CONS32_DEVICE_OK;
    while (rows--) {
        uint32_t enabled = g2_guard_begin(&status);
        if (!status && __builtin_movew(dst, src, count)) {
            status = CONS32_DEVICE_REFUSED;
        }
        g2_guard_end(enabled);
        if (status || !rows) {
            break;
        }
        dst += dst_step;
        src += src_step;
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
    return copy_rows(dst, cells, CONS32_GLYPH_COLUMNS, stride, count, rows);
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
    return copy_rows(dst, src, step, step, w, h);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
