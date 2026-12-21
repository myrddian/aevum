/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// V2 has one raster and no glyph plane. Keep the painted desktop
// in back, redraw changed character rows over it in composite, then copy
// the finished surface to the current hardware back page. Transient cursor
// and window previews are drawn last, so they never contaminate a snapshot.

#define COMPACT_ROWS (GUI_HEIGHT / GUI_CELL_H)
#define COMPACT_EMPTY 0x10000020u
#define COMPACT_TRANSPARENT (1u << 28)

static Bool compact_display, compact_present, compact_dirty;
static Bool compact_caught; // CompactCatchUp has asked for its compose since the last change
static Bool compact_changed; // a cell changed since CompactCatchUp last looked
static CoreView composite, raster_page, text_view;
static CoreResource painted, combined, text_pixels;
static U32 compact_cells[GUI_COLUMNS * COMPACT_ROWS];
static U0 DesktopOverlay();
static U0 RestoreOverlay();
static I32 output_page;

class RasterRow {
    I32 left, right, key;
    Bool fallback, mapped;
};

static class RasterRow compact_row[COMPACT_ROWS];

static Bool CompactDisplay()
{
    return compact_display;
}

static volatile U32 *ScreenMap()
{
    return compact_display ? compact_cells : CONS32_GLYPH_MAP;
}

static I32 CompactSurface(Bool boot, CoreResource *resource, CoreView *view)
{
    CoreSurface s = {0, GUI_WIDTH, GUI_HEIGHT, GUI_WIDTH, 8, CORE_VRAM, 0, 0};
    I32 status = boot ? core_alloc(display, CORE_VRAM, GUI_WIDTH * GUI_HEIGHT, 0, resource) : 0;
    return status ? status : core_view(display, *resource, &s, view);
}

#include "blit_pp.HC"
#include "tile_fallback.HC"
#include "tile_text.HC"
#include "smooth_text.HC"

static I32 TextOpen();

static I32 CompactOpen(Bool boot)
{
    I32 status = core_backbuffer(display, CORE_RASTER_BACK, &raster_page);
    if (!status) {
        status = CompactSurface(boot, &painted, &back);
    }
    if (!status) {
        status = CompactSurface(boot, &combined, &composite);
    }
    if (!status) {
        status = CompactSurface(boot, &text_pixels, &text_view);
    }
    if (!status) {
        status = StartPP();
    }
    if (!status) {
        status = TileOpen(boot);
    }
    if (!status) {
        status = SmoothOpen(boot);
    }
    return status ? status : TextOpen();
}

static U0 CompactSpan(I32 y, I32 left, I32 width)
{
    class RasterRow *row = &compact_row[y];
    compact_dirty = true;
    compact_caught = false;
    compact_changed = true;
    row->mapped = false;
    if (!row->right || row->left > left) {
        row->left = left;
    }
    if (row->right < left + width) {
        row->right = left + width;
    }
}

// Rebuild the map and both pages after an epoch change or discarded draft.
static U0 CompactInvalidate()
{
    style_count = 0;
    for (I32 y = 0; y < COMPACT_ROWS; y++) {
        CompactSpan(y, 0, GUI_COLUMNS);
    }
}

static U0 CompactReset()
{
    for (U32 n = 0; n < 256; n++) {
        for (U32 bit = 0; bit < 8; bit++) {
            if (n & (128u >> bit)) {
                font_mask[n][bit / 4] |= 255u << (8 * (bit % 4));
            }
        }
    }
    __builtin_fillw(compact_cells, COMPACT_EMPTY, GUI_COLUMNS * COMPACT_ROWS);
    CompactInvalidate();
}

static Bool CompactBounds(I32 x, I32 y, I32 w, I32 h)
{
    if (x < 0 || y < 0 || x >= GUI_COLUMNS || y >= COMPACT_ROWS ||
        w < 0 || h < 0 || w > GUI_COLUMNS - x || h > COMPACT_ROWS - y) {
        failure = CONS32_DEVICE_INVALID;
        return false;
    }
    return w && h;
}

static U0 DisplayRows(I32 x, I32 y, U32 *words, I32 stride, I32 w, I32 h);

static U0 CompactFill(I32 x, I32 y, I32 w, I32 h, U32 cell, U32 edge)
{
    if (!CompactBounds(x, y, w, h)) {
        return;
    }
    // A blank bottom row often differs only at the old cursor.
    // Let the row comparison trim the untouched paper in this case.
    if (h == 1) {
        U32 line[GUI_COLUMNS];
        __builtin_fillw(line, cell, w);
        line[0] = edge;
        line[w - 1] = edge;
        DisplayRows(x, y, line, w, w, 1);
        return;
    }
    for (I32 i = 0; i < h; i++) {
        U32 *row = compact_cells + (y + i) * GUI_COLUMNS + x;
        row[0] = edge;
        if (w > 2) {
            __builtin_fillw(row + 1, cell, w - 2);
        }
        row[w - 1] = edge;
        CompactSpan(y + i, x, w);
    }
}

static U0 CompactMove(I32 x, I32 y, I32 sx, I32 sy, I32 w, I32 h)
{
    if (!CompactBounds(x, y, w, h) || !CompactBounds(sx, sy, w, h)) {
        return;
    }
    for (I32 i = 0; i < h; i++) {
        I32 r = y > sy ? h - 1 - i : i;
        U32 *dst = compact_cells + (y + r) * GUI_COLUMNS + x;
        U32 *src = compact_cells + (sy + r) * GUI_COLUMNS + sx;
        if (y != sy) {
            __builtin_movew(dst, src, w);
        } else {
            memmove(dst, src, 4 * w);
        }
        Bool mapped = w > 8 && x == sx && y != sy && TileMove(y + r, sy + r, x, w);
        CompactSpan(y + r, x, w);
        compact_row[y + r].mapped = mapped;
    }
}

static U0 DisplayRows(I32 x, I32 y, U32 *words, I32 stride, I32 w, I32 h)
{
    if (!compact_display) {
        glyph_activity = glyph_activity || y != GUI_WHO_ROW;
        failure = core_glyph_rows(display, x, y, words, stride, w, h);
        return;
    }
    if (!CompactBounds(x, y, w, h)) {
        return;
    }
    for (I32 i = 0; i < h; i++) {
        U32 *dst = compact_cells + (y + i) * GUI_COLUMNS + x;
        U32 *src = words + i * stride;
        I32 first = 0;
        I32 end = w;
        while (first < end && dst[first] == src[first]) {
            first++;
        }
        if (first < end) {
            while (dst[end - 1] == src[end - 1]) {
                end--;
            }
            __builtin_movew(dst + first, src + first, end - first);
            CompactSpan(y + i, x + first, end - first);
        }
    }
}

// Keep the bar's row separate so a message there cannot turn a small
// scroll at the foot of the screen into a nearly full-screen pass.
static CoreRect pending_text[2][2];
static CoreRect raster_patch;
static Bool compact_activity;

static U0 IncludeArea(CoreRect *box, CoreRect r)
{
    if (!r.w) {
        return;
    }
    if (!box->w) {
        *box = r;
        return;
    }
    I32 right = box->x + box->w;
    I32 bottom = box->y + box->h;
    if (r.x < box->x) {
        box->x = r.x;
    }
    if (r.y < box->y) {
        box->y = r.y;
    }
    box->w = (right > r.x + r.w ? right : r.x + r.w) - box->x;
    box->h = (bottom > r.y + r.h ? bottom : r.y + r.h) - box->y;
}

static U0 CompactCompose()
{
    // Cursor motion and a captured window only touch the output page.
    // A page still owing a repair must catch up before the overlay.
    if (compact_present && !recording && !compact_dirty && !raster_patch.w &&
        !pending_text[output_page][0].w && !pending_text[output_page][1].w && ScreenDraft()) {
        compact_activity = true;
        compact_present = false;
        RestoreOverlay();
        DesktopOverlay();
        return;
    }
    Bool repaint = recording && !raster_patch.w;
    CoreRect areas[2] = {0};
    areas[0] = raster_patch;
    raster_patch.w = 0;
    if ((!recording && !compact_dirty && !compact_present) || !ScreenDraft()) {
        return;
    }
    // A layout change can retire every visible style at once. Repack
    // a saturated map so colours from closed windows release their banks.
    if (repaint && compact_dirty && style_count == TILE_BANKS) {
        CompactInvalidate();
    }
    if (compact_dirty) {
        TileUpload();
    }
    for (I32 y = 0; y < COMPACT_ROWS; y++) {
        class RasterRow *r = &compact_row[y];
        if (r->right) {
            CoreRect rect = {r->left * 8, y * 16, (r->right - r->left) * 8, 16};
            IncludeArea(&areas[y == GUI_BAR_ROW], rect);
            r->right = 0;
        }
    }
    compact_activity = repaint || compact_present || areas[0].w || areas[1].w;
    if (repaint) {
        CoreRect full = {0, 0, GUI_WIDTH, GUI_HEIGHT};
        areas[0] = full;
        areas[1].w = 0;
        memset(pending_text, 0, sizeof(pending_text));
    }
    for (I32 i = 0; i < 2; i++) {
        TileDraw(areas[i]);
        IncludeArea(&pending_text[0][i], areas[i]);
        IncludeArea(&pending_text[1][i], areas[i]);
    }
    for (I32 i = 0; i < 2; i++) {
        CoreRect r = pending_text[output_page][i];
        CopyRegion(raster_page, r, read_done, r.x, r.y);
        pending_text[output_page][i].w = 0;
    }
    if (!failure) {
        RestoreOverlay();
        DesktopOverlay();
    }
    compact_dirty = false;
    compact_present = false;
}

// Once a second: after a second with no change, while a page still owes text, one cell is marked
// changed, once after each change, so that a compose pays the debt while the screen is idle and the
// next change, typing after a window moved, waits less for the copy. A busy screen pays as it goes.
// The who line's redraws used to do this. The cell is the last row's last, DESKTOP's taskbar or a
// tiled pane, which a compose sends again unchanged. A compose asked for with compact_present alone
// instead had a new window's upload refused (tests/gui/shadows.py, six shells).
static U0 CompactCatchUp()
{
    Bool owed = pending_text[0][0].w || pending_text[0][1].w || pending_text[1][0].w || pending_text[1][1].w;

    if (compact_changed) {
        compact_changed = false;
        return;
    }
    if (compact_display && owed && !compact_caught) {
        CompactSpan(GUI_ROWS - 1, GUI_COLUMNS - 1, 1);
        compact_caught = true;
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
