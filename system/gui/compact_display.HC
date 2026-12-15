/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Compact V2 has one raster and no glyph plane. Keep the painted desktop
// in back, redraw changed character rows over it in composite, then copy
// the finished surface to the current hardware back page. Transient cursor
// and window previews are drawn last, so they never contaminate a snapshot.

#define COMPACT_ROWS (GUI_HEIGHT / GUI_CELL_H)
#define COMPACT_EMPTY 0x10000020u
#define COMPACT_TRANSPARENT (1u << 28)

static Bool compact_display, compact_present, compact_dirty;
static CoreView composite, raster_page, text_view;
static CoreResource painted, combined, text_pixels;
static U32 compact_cells[GUI_COLUMNS * COMPACT_ROWS];
static U32 uploaded_cells[GUI_COLUMNS * COMPACT_ROWS];
static U32 row_pixels[GUI_WIDTH * GUI_CELL_H / 4], font_mask[256][2];
static U0 DesktopOverlay();

class RasterRow {
    CoreRect span;
    I32 key, fill;
    Bool dirty, uploaded;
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
    return status;
}

static U0 CompactDirty(I32 y)
{
    compact_dirty = true;
    compact_row[y].dirty = true;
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
    for (I32 y = 0; y < COMPACT_ROWS; y++) {
        compact_row[y].uploaded = false;
        CompactDirty(y);
    }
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

static U0 CompactFill(I32 x, I32 y, I32 w, I32 h, U32 cell, U32 edge)
{
    if (!CompactBounds(x, y, w, h)) {
        return;
    }
    for (I32 i = 0; i < h; i++) {
        U32 *row = compact_cells + (y + i) * GUI_COLUMNS + x;
        row[0] = edge;
        if (w > 2) {
            __builtin_fillw(row + 1, cell, w - 2);
        }
        row[w - 1] = edge;
        CompactDirty(y + i);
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
        memmove(dst, src, 4 * w);
        CompactDirty(y + r);
    }
}

static U0 DisplayRows(I32 x, I32 y, U32 *words, I32 stride, I32 w, I32 h)
{
    if (!compact_display) {
        failure = core_glyph_rows(display, x, y, words, stride, w, h);
        return;
    }
    if (!CompactBounds(x, y, w, h)) {
        return;
    }
    for (I32 i = 0; i < h; i++) {
        U32 *dst = compact_cells + (y + i) * GUI_COLUMNS + x;
        U32 *src = words + i * stride;
        if (memcmp(dst, src, 4 * w)) {
            __builtin_movew(dst, src, w);
            CompactDirty(y + i);
        }
    }
}

static Bool CompactBlank(U32 cell)
{
    return (cell & 255) == 32;
}

// At most 128 pairs of colours occur on a line. Any transparent cell
// frees at least one index, so no theme colour has to be reserved.
static I32 CompactKey(U32 *cells, I32 count)
{
    U32 used[8] = {0};
    Bool transparent = false;
    for (I32 i = 0; i < count; i++) {
        U32 cell = cells[i];
        U32 fg = (cell >> 12) & 255;
        U32 bg = (cell >> 20) & 255;
        used[fg >> 5] |= 1u << (fg & 31);
        if (cell & COMPACT_TRANSPARENT) {
            transparent = true;
        } else {
            used[bg >> 5] |= 1u << (bg & 31);
        }
    }
    if (transparent) {
        for (I32 k = 255; k >= 0; k--) {
            if (!(used[k >> 5] & (1u << (k & 31)))) {
                return k;
            }
        }
    }
    return -1;
}

static U0 CompactRender(U32 *cells, I32 count, I32 key)
{
    const volatile U8 *font = software_font();
    for (I32 i = 0; i < count; i++) {
        U32 cell = cells[i];
        U32 paper = ((cell & COMPACT_TRANSPARENT) ? key : ((cell >> 20) & 255)) * 0x01010101u;
        U32 ink = (((cell >> 12) & 255) * 0x01010101u) ^ paper;
        I32 base = (cell & 255) * GUI_CELL_H;
        U32 *dst = row_pixels + 2 * i;
        for (I32 j = 0; j < GUI_CELL_H; j++) {
            U32 *mask = font_mask[font[base + j]];
            dst[0] = paper ^ (ink & mask[0]);
            dst[1] = paper ^ (ink & mask[1]);
            dst += GUI_WIDTH / 4;
        }
    }
}

static U0 CompactUploadSpan(I32 y, I32 left, I32 right)
{
    U32 *cells = compact_cells + y * GUI_COLUMNS;
    class RasterRow *row = &compact_row[y];
    // A keystroke or cursor blink normally changes just one cell.
    // Mark unuploaded cells with a reserved high-bit pattern, since
    // zero is a valid cell. A new transparent key invalidates the row.
    U32 *old = uploaded_cells + y * GUI_COLUMNS;
    I32 key = CompactKey(cells + left, right - left);
    if (row->uploaded && row->key == key) {
        while (left < right && cells[left] == old[left]) {
            left++;
        }
        while (right > left && cells[right - 1] == old[right - 1]) {
            right--;
        }
        if (left == right) {
            return;
        }
    } else {
        __builtin_fillw(old, 0xFFFFFFFFu, GUI_COLUMNS);
    }
    row->key = key;
    row->uploaded = false;
    CompactRender(cells + left, right - left, key);
    U32 offset = row->span.y * GUI_WIDTH + left * 8;
    U32 width = (right - left) * 8;
    if (width == GUI_WIDTH) {
        failure = core_upload(display, text_pixels, offset, (U8 *)row_pixels, sizeof(row_pixels), NULL);
    } else {
        for (I32 i = 0; i < GUI_CELL_H && !failure; i++) {
            U8 *src = (U8 *)row_pixels + i * GUI_WIDTH;
            failure = core_upload(display, text_pixels, offset, src, width, NULL);
            offset += GUI_WIDTH;
        }
    }
    if (!failure) {
        __builtin_movew(old + left, cells + left, right - left);
        row->uploaded = true;
    }
}

static U0 CompactUpload(I32 y)
{
    U32 *cells = compact_cells + y * GUI_COLUMNS;
    class RasterRow *row = &compact_row[y];
    I32 left = 0;
    I32 right = GUI_COLUMNS;
    while (left < right && CompactBlank(cells[left]) && (cells[left] & COMPACT_TRANSPARENT)) {
        left++;
    }
    while (right > left && CompactBlank(cells[right - 1]) && (cells[right - 1] & COMPACT_TRANSPARENT)) {
        right--;
    }
    row->span.x = left * 8;
    row->span.y = y * GUI_CELL_H;
    row->span.w = (right - left) * 8;
    row->span.h = GUI_CELL_H;
    if (left == right) {
        return;
    }
    // Common empty console rows are a single fill with no CPU upload.
    row->fill = (cells[left] >> 20) & 255;
    for (I32 i = left; i < right; i++) {
        if (!CompactBlank(cells[i]) || (cells[i] & COMPACT_TRANSPARENT) ||
            ((cells[i] >> 20) & 255) != row->fill) {
            row->fill = -1;
            break;
        }
    }
    if (row->fill >= 0) {
        return;
    }
    CompactUploadSpan(y, left, right);
}

static U0 CompactPaint(class RasterRow *row)
{
    CoreRect r = row->span;
    if (r.w) {
        if (row->fill >= 0) {
            failure = draw_fill(&draft, composite, r, row->fill, 0);
        } else if (row->key >= 0) {
            failure = draw_key(&draft, composite, r.x, r.y, text_view, r, row->key, 0);
        } else {
            failure = draw_copy(&draft, composite, r.x, r.y, text_view, r, 0);
        }
    }
}

static U0 CompactCompose()
{
    CoreRect screen = {0, 0, GUI_WIDTH, GUI_HEIGHT};
    Bool repaint = recording;
    if ((!repaint && !compact_dirty && !compact_present) || !ScreenDraft()) {
        return;
    }
    // All changed spans share one allocation. Finish uploads before
    // the first copy pins it in the draft.
    for (I32 y = 0; y < COMPACT_ROWS && !failure; y++) {
        if (compact_row[y].dirty) {
            CompactUpload(y);
        }
    }
    if (repaint && !failure) {
        failure = draw_copy(&draft, composite, 0, 0, back, screen, 0);
    }
    for (I32 y = 0; y < COMPACT_ROWS && !failure; y++) {
        class RasterRow *row = &compact_row[y];
        if (row->dirty && !repaint) {
            CoreRect band = {0, y * GUI_CELL_H, GUI_WIDTH, GUI_CELL_H};
            failure = draw_copy(&draft, composite, 0, band.y, back, band, 0);
        }
        if (!failure && (repaint || row->dirty)) {
            CompactPaint(row);
        }
        row->dirty = false;
    }
    if (!failure) {
        failure = draw_copy(&draft, raster_page, 0, 0, composite, screen, 0);
    }
    if (!failure) {
        DesktopOverlay();
    }
    compact_dirty = false;
    compact_present = false;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
