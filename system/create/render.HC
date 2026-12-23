/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// What the map and art views share. Map cells, tiles and sprite frames are content: they draw the
// world's own colour indices, scaled, from its surfaces (sheets.HC). Without those they draw straight
// into the canvas's pixels, and then say so with kit_canvas_pixels for a window that draws with lists.
// Their frames are chrome, drawn in theme roles.
#define LINE_MAX 512

// Copies n indices to row y from x, within the canvas's clip.
static U0 ContentLine(KitCanvas *canvas, I32 x, I32 y, const U8 *src, I32 n)
{
    KitRect c = canvas->clip;
    I32 left = c.x > 0 ? c.x : 0;
    I32 right = c.x + c.w < canvas->stride ? c.x + c.w : canvas->stride;
    I32 top = c.y > 0 ? c.y : 0;
    I32 bottom = c.y + c.h < canvas->height ? c.y + c.h : canvas->height;
    if (y < top || y >= bottom) {
        return;
    }
    I32 a = x > left ? x : left;
    I32 b = x + n < right ? x + n : right;
    if (b > a) {
        memcpy(canvas->pixels + y * canvas->stride + a, src + (a - x), b - a);
    }
}

// Says that the w by h box at (x, y), every pixel of which ContentLine wrote, is the canvas's pixels.
static U0 ContentDone(KitCanvas *canvas, I32 x, I32 y, I32 w, I32 h)
{
    KitRect r;
    r.x = x;
    r.y = y;
    r.w = w;
    r.h = h;
    kit_canvas_pixels(canvas, r, false);
}

// A side by side square of indices at (x, y), each scale pixels square.
static U0 Preview(KitCanvas *canvas, const U8 *src, I32 side, I32 x, I32 y, I32 scale)
{
    U8 line[LINE_MAX];
    I32 w = side * scale;
    for (I32 v = 0; v < side; v++) {
        for (I32 u = 0; u < side; u++) {
            __builtin_fillb(line + u * scale, *src++, scale);
        }
        for (I32 k = 0; k < scale; k++) {
            ContentLine(canvas, x, y + v * scale + k, line, w);
        }
    }
    ContentDone(canvas, x, y, w, w);
}

// A one pixel frame in role around the w by h box at (x, y).
static U0 Outline(KitCanvas *canvas, I32 x, I32 y, I32 w, I32 h, U8 role)
{
    KitRect edge;
    edge.x = x;
    edge.y = y;
    edge.w = w;
    edge.h = 1;
    kit_fill(canvas, edge, role);
    edge.y = y + h - 1;
    kit_fill(canvas, edge, role);
    edge.y = y;
    edge.w = 1;
    edge.h = h;
    kit_fill(canvas, edge, role);
    edge.x = x + w - 1;
    kit_fill(canvas, edge, role);
}

// Whether (x, y) is in area. The views test the pointer with it.
static Bool Inside(KitRect a, I32 x, I32 y)
{
    return x >= a.x && y >= a.y && x < a.x + a.w && y < a.y + a.h;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
