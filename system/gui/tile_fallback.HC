/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// A single TILE map has sixteen palette banks. When a row exceeds
// the available styles, keep its exact colours by expanding that row
// alone. Use a per-row key so that even palette index 255 is legal.
static U32 row_pixels[GUI_WIDTH * GUI_CELL_H / 4], font_mask[256][2];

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

static U0 FallbackUpload(I32 y)
{
    U32 *cells = compact_cells + y * GUI_COLUMNS;
    I32 key = CompactKey(cells, GUI_COLUMNS);
    compact_row[y].key = key;
    CompactRender(cells, GUI_COLUMNS, key);
    failure = core_upload(display, text_pixels, y * sizeof(row_pixels), (U8 *)row_pixels, sizeof(row_pixels), NULL);
}

static U0 FallbackDraw(I32 y)
{
    CoreRect r = {0, y * GUI_CELL_H, GUI_WIDTH, GUI_CELL_H};
    I32 key = compact_row[y].key;
    if (key < 0) {
        failure = draw_copy(&draft, composite, 0, r.y, text_view, r, 0);
    } else {
        failure = draw_key(&draft, composite, 0, r.y, text_view, r, key, 0);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
