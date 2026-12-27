/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// What the map and art views share. Map cells, tiles and sprite frames are content: they draw the
// world's own colour indices, scaled, from its surfaces (sheets.HC), or without those as fills. Their
// frames are chrome, drawn in theme roles.

// A side by side square of indices at (x, y), each scale pixels square: a fill for each run in a row.
static U0 Preview(KitCanvas *canvas, const U8 *src, I32 side, I32 x, I32 y, I32 scale)
{
    KitRect run;
    run.h = scale;
    for (I32 v = 0; v < side; v++, src += side) {
        run.y = y + v * scale;
        for (I32 u = 0; u < side;) {
            I32 end = u + 1;
            while (end < side && src[end] == src[u]) {
                end++;
            }
            run.x = x + u * scale;
            run.w = (end - u) * scale;
            kit_fill_color(canvas, run, src[u]);
            u = end;
        }
    }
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
