/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "storage.h"
#include <aevum.h>
#include <aevum_g2_driver.h>

/* The single-buffered glyph plane is independent of raster drafts, like the
 * palette and display Copper. The driver guards each transfer. */
static AevumDeviceStatus plane(CoreContext ctx)
{
    if (!gc_context(ctx) || gc_state.caps.width != 1024) {
        return AEVUM_DEVICE_INVALID;
    }
    return gc_state.lost ? AEVUM_DEVICE_LOST : AEVUM_DEVICE_OK;
}

AevumDeviceStatus core_glyphs(CoreContext ctx, const CoreGlyphs *config)
{
    AevumDeviceStatus status = plane(ctx);
    if (status) {
        return status;
    }
    if (!gc_buffer(config, sizeof *config)) {
        return AEVUM_DEVICE_INVALID;
    }
    AevumG2Glyphs value = {config->enabled, config->cell, config->font, config->origin_x,
                            config->origin_y};
    return gc_result(g2_glyphs(&value));
}

AevumDeviceStatus core_glyph_rows(CoreContext ctx, uint32_t x, uint32_t y, const uint32_t *cells,
                                   uint32_t stride, uint32_t count, uint32_t rows)
{
    AevumDeviceStatus status = plane(ctx);
    if (status) {
        return status;
    }
    if (x >= AEVUM_GLYPH_COLUMNS || y >= AEVUM_GLYPH_ROWS || count > AEVUM_GLYPH_COLUMNS - x ||
        rows > AEVUM_GLYPH_ROWS - y || stride < count || stride > 65536) {
        return AEVUM_DEVICE_INVALID;
    }
    if (!count || !rows) {
        return AEVUM_DEVICE_OK;
    }
    if (!gc_buffer(cells, ((rows - 1) * stride + count) * sizeof *cells)) {
        return AEVUM_DEVICE_INVALID;
    }
    return gc_result(g2_driver_glyph_rows(x, y, cells, stride, count, rows));
}

AevumDeviceStatus core_glyph_fill(CoreContext ctx, CoreRect bounds, uint32_t cell, uint32_t edge)
{
    AevumDeviceStatus status = plane(ctx);
    if (status) {
        return status;
    }
    uint32_t x = bounds.x, y = bounds.y, w = bounds.w, h = bounds.h;
    if (x >= AEVUM_GLYPH_COLUMNS || y >= AEVUM_GLYPH_ROWS || w > AEVUM_GLYPH_COLUMNS - x ||
        h > AEVUM_GLYPH_ROWS - y) {
        return AEVUM_DEVICE_INVALID;
    }
    if (!w || !h) {
        return AEVUM_DEVICE_OK;
    }
    return gc_result(g2_driver_glyph_fill(x, y, w, h, cell, edge));
}

AevumDeviceStatus core_glyph_move(CoreContext ctx, uint32_t dx, uint32_t dy, uint32_t sx,
                                   uint32_t sy, uint32_t w, uint32_t h)
{
    AevumDeviceStatus status = plane(ctx);
    if (status) {
        return status;
    }
    if (dx >= AEVUM_GLYPH_COLUMNS || sx >= AEVUM_GLYPH_COLUMNS || w > AEVUM_GLYPH_COLUMNS - dx ||
        w > AEVUM_GLYPH_COLUMNS - sx || dy >= AEVUM_GLYPH_ROWS || sy >= AEVUM_GLYPH_ROWS ||
        h > AEVUM_GLYPH_ROWS - dy || h > AEVUM_GLYPH_ROWS - sy ||
        (dy == sy && dx != sx && (dx > sx ? dx - sx : sx - dx) < w)) {
        return AEVUM_DEVICE_INVALID;
    }
    if (!w || !h || (dx == sx && dy == sy)) {
        return AEVUM_DEVICE_OK;
    }
    return gc_result(g2_driver_glyph_move(dx, dy, sx, sy, w, h));
}

AevumDeviceStatus core_glyph_load(CoreContext ctx, uint32_t first, const uint8_t *bits,
                                   uint32_t bytes)
{
    AevumDeviceStatus status = plane(ctx);
    return status ? status : gc_result(g2_glyph_load(first, bits, bytes));
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
