/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "storage.h"
#include <cons32.h>
#include <cons32_g2_driver.h>

/* The single-buffered glyph plane is independent of raster drafts, like the
 * palette and display Copper. The driver guards each transfer. */
static Cons32DeviceStatus plane(CoreContext ctx)
{
    if (!gc_context(ctx) || gc_state.caps.width != 1024) {
        return CONS32_DEVICE_INVALID;
    }
    return gc_state.lost ? CONS32_DEVICE_LOST : CONS32_DEVICE_OK;
}

Cons32DeviceStatus core_glyphs(CoreContext ctx, const CoreGlyphs *config)
{
    Cons32DeviceStatus status = plane(ctx);
    if (status) {
        return status;
    }
    if (!gc_buffer(config, sizeof *config)) {
        return CONS32_DEVICE_INVALID;
    }
    Cons32G2Glyphs value = {config->enabled, config->cell, config->font, config->origin_x,
                            config->origin_y};
    return gc_result(g2_glyphs(&value));
}

Cons32DeviceStatus core_glyph_rows(CoreContext ctx, uint32_t x, uint32_t y, const uint32_t *cells,
                                   uint32_t stride, uint32_t count, uint32_t rows)
{
    Cons32DeviceStatus status = plane(ctx);
    if (status) {
        return status;
    }
    if (x >= CONS32_GLYPH_COLUMNS || y >= CONS32_GLYPH_ROWS || count > CONS32_GLYPH_COLUMNS - x ||
        rows > CONS32_GLYPH_ROWS - y || stride < count || stride > 65536) {
        return CONS32_DEVICE_INVALID;
    }
    if (!count || !rows) {
        return CONS32_DEVICE_OK;
    }
    if (!gc_buffer(cells, ((rows - 1) * stride + count) * sizeof *cells)) {
        return CONS32_DEVICE_INVALID;
    }
    return gc_result(g2_driver_glyph_rows(x, y, cells, stride, count, rows));
}

Cons32DeviceStatus core_glyph_fill(CoreContext ctx, CoreRect bounds, uint32_t cell, uint32_t edge)
{
    Cons32DeviceStatus status = plane(ctx);
    if (status) {
        return status;
    }
    uint32_t x = bounds.x, y = bounds.y, w = bounds.w, h = bounds.h;
    if (x >= CONS32_GLYPH_COLUMNS || y >= CONS32_GLYPH_ROWS || w > CONS32_GLYPH_COLUMNS - x ||
        h > CONS32_GLYPH_ROWS - y) {
        return CONS32_DEVICE_INVALID;
    }
    if (!w || !h) {
        return CONS32_DEVICE_OK;
    }
    return gc_result(g2_driver_glyph_fill(x, y, w, h, cell, edge));
}

Cons32DeviceStatus core_glyph_move(CoreContext ctx, uint32_t dx, uint32_t dy, uint32_t sx,
                                   uint32_t sy, uint32_t w, uint32_t h)
{
    Cons32DeviceStatus status = plane(ctx);
    if (status) {
        return status;
    }
    if (dx >= CONS32_GLYPH_COLUMNS || sx >= CONS32_GLYPH_COLUMNS || w > CONS32_GLYPH_COLUMNS - dx ||
        w > CONS32_GLYPH_COLUMNS - sx || dy >= CONS32_GLYPH_ROWS || sy >= CONS32_GLYPH_ROWS ||
        h > CONS32_GLYPH_ROWS - dy || h > CONS32_GLYPH_ROWS - sy ||
        (dy == sy && dx != sx && (dx > sx ? dx - sx : sx - dx) < w)) {
        return CONS32_DEVICE_INVALID;
    }
    if (!w || !h || (dx == sx && dy == sy)) {
        return CONS32_DEVICE_OK;
    }
    return gc_result(g2_driver_glyph_move(dx, dy, sx, sy, w, h));
}

Cons32DeviceStatus core_glyph_load(CoreContext ctx, uint32_t first, const uint8_t *bits,
                                   uint32_t bytes)
{
    Cons32DeviceStatus status = plane(ctx);
    return status ? status : gc_result(g2_glyph_load(first, bits, bytes));
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
