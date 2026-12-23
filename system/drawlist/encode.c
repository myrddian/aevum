/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "drawlist.h"

/* The encoder: each command is appended whole or not at all. */

static uint32_t *begin(DlList *l, uint32_t op, uint32_t words)
{
    if (l->count < 0 || l->capacity - l->count < (int32_t)words) {
        return NULL;
    }
    uint32_t *at = l->words + l->count;
    at[0] = op | words << 16;
    l->count += (int32_t)words;
    return at;
}

bool dl_clip(DlList *l, int32_t x, int32_t y, int32_t w, int32_t h)
{
    uint32_t *c = begin(l, DL_CLIP, 5);
    if (!c) {
        return false;
    }
    c[1] = (uint32_t)x;
    c[2] = (uint32_t)y;
    c[3] = (uint32_t)w;
    c[4] = (uint32_t)h;
    return true;
}

bool dl_fill(DlList *l, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t index)
{
    uint32_t *c = begin(l, DL_FILL, 6);
    if (!c) {
        return false;
    }
    c[1] = (uint32_t)x;
    c[2] = (uint32_t)y;
    c[3] = (uint32_t)w;
    c[4] = (uint32_t)h;
    c[5] = index;
    return true;
}

bool dl_style(DlList *l, int32_t k, uint8_t fg, uint8_t bg)
{
    return dl_style_font(l, k, fg, bg, false);
}

bool dl_style_font(DlList *l, int32_t k, uint8_t fg, uint8_t bg, bool smooth)
{
    uint32_t *c = begin(l, DL_STYLE, 4);
    if (!c) {
        return false;
    }
    c[1] = (uint32_t)k | (smooth ? DL_STYLE_SMOOTH : 0u);
    c[2] = fg;
    c[3] = bg;
    return true;
}

/* Glyph i's char is byte 2i and its style byte 2i + 1, little-endian in the words after the operands. */
bool dl_text(DlList *l, int32_t x, int32_t y, const uint8_t *chars, const uint8_t *styles, int32_t count)
{
    if (count < 0 || count > 0xffff) {
        return false;
    }
    int32_t packed = (2 * count + 3) / 4;
    uint32_t *c = begin(l, DL_TEXT, (uint32_t)(4 + packed));
    if (!c) {
        return false;
    }
    c[1] = (uint32_t)x;
    c[2] = (uint32_t)y;
    c[3] = (uint32_t)count;
    for (int32_t i = 0; i < packed; i++) {
        c[4 + i] = 0;
    }
    for (int32_t i = 0; i < count; i++) {
        c[4 + i / 2] |= (uint32_t)chars[i] << (16 * (i & 1));
        c[4 + i / 2] |= (uint32_t)styles[i] << (16 * (i & 1) + 8);
    }
    return true;
}

bool dl_copy(DlList *l, int32_t sx, int32_t sy, int32_t w, int32_t h, int32_t dx, int32_t dy)
{
    uint32_t *c = begin(l, DL_COPY, 7);
    if (!c) {
        return false;
    }
    c[1] = (uint32_t)sx;
    c[2] = (uint32_t)sy;
    c[3] = (uint32_t)w;
    c[4] = (uint32_t)h;
    c[5] = (uint32_t)dx;
    c[6] = (uint32_t)dy;
    return true;
}

bool dl_pixels(DlList *l, int32_t x, int32_t y, int32_t w, int32_t h, int32_t key)
{
    uint32_t *c = begin(l, key < 0 ? DL_PIXELS : DL_KEYED, key < 0 ? 5 : 6);
    if (!c) {
        return false;
    }
    c[1] = (uint32_t)x;
    c[2] = (uint32_t)y;
    c[3] = (uint32_t)w;
    c[4] = (uint32_t)h;
    if (key >= 0) {
        c[5] = (uint32_t)key;
    }
    return true;
}

/* A command of count operands, at most 8. */
static bool put(DlList *l, uint32_t op, const int32_t *operands, uint32_t count)
{
    uint32_t *c = begin(l, op, count + 1);
    if (!c) {
        return false;
    }
    for (uint32_t i = 0; i < count; i++) {
        c[i + 1] = (uint32_t)operands[i];
    }
    return true;
}

bool dl_line(DlList *l, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint8_t index)
{
    const int32_t operands[5] = {x0, y0, x1, y1, index};
    return put(l, DL_LINE, operands, 5);
}

bool dl_shape(DlList *l, uint32_t op, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t index)
{
    const int32_t operands[5] = {x, y, w, h, index};
    return (op == DL_FRAME || op == DL_ELLIPSE || op == DL_DISC) && put(l, op, operands, 5);
}

bool dl_triangle(DlList *l, const int32_t points[6], uint8_t index)
{
    int32_t operands[7];
    memcpy(operands, points, 6 * sizeof operands[0]);
    operands[6] = index;
    return put(l, DL_TRIANGLE, operands, 7);
}

bool dl_surface(DlList *l, int32_t id, const int32_t source[4], int32_t x, int32_t y, int32_t key)
{
    const int32_t operands[8] = {id, source[0], source[1], source[2], source[3], x, y, key < 0 ? -1 : key};
    return put(l, DL_SURFACE, operands, 8);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
