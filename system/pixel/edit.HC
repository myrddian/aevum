/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

static U0 Select(I32 x, I32 y)
{
    mark.x = x < start_x ? x : start_x;
    mark.y = y < start_y ? y : start_y;
    mark.w = x + start_x - 2 * mark.x + 1;
    mark.h = y + start_y - 2 * mark.y + 1;
    notice = "MARKED";
}

// Interpolate across any pointer samples coalesced between desktop frames.
static U0 Stroke(I32 x, I32 y)
{
    I32 dx = x > cx ? x - cx : cx - x;
    I32 dy = y > cy ? y - cy : cy - y;
    I32 n = dx > dy ? dx : dy;

    for (I32 i = 1; i <= n; i++) {
        I32 u = (cx * (n - i) + x * i + n / 2) / n;
        I32 v = (cy * (n - i) + y * i + n / 2) / n;
        pixels[v * SIDE + u] = tool == 'E' ? 0 : ink;
    }
}

static U0 Clear()
{
    Snapshot();
    if (mark.w) {
        for (I32 y = 0; y < mark.h; y++) {
            memset(pixels + (mark.y + y) * SIDE + mark.x, 0, mark.w);
        }
    } else {
        memset(pixels, 0, AREA);
    }
    notice = "CLEARED";
}

// Mark on enqueue so the queue cannot grow past one entry per pixel.
static U32 queue[MAX_AREA];
static U8 before[MAX_AREA];

static I32 Visit(I32 pos, U8 old, I32 tail)
{
    if (pixels[pos] == old) {
        pixels[pos] = ink;
        queue[tail++] = pos;
    }
    return tail;
}

static U0 Flood()
{
    I32 at = cy * SIDE + cx;
    U8 old = pixels[at];
    if (old == ink) {
        return;
    }
    Snapshot();
    I32 tail = Visit(at, old, 0);
    for (I32 i = 0; i < tail; i++) {
        I32 p = queue[i];
        if (p % SIDE) {
            tail = Visit(p - 1, old, tail);
        }
        if (p % SIDE < SIDE - 1) {
            tail = Visit(p + 1, old, tail);
        }
        if (p >= SIDE) {
            tail = Visit(p - SIDE, old, tail);
        }
        if (p + SIDE < AREA) {
            tail = Visit(p + SIDE, old, tail);
        }
    }
    notice = "FILLED";
}

static U0 Flip(Bool horizontal)
{
    I32 w = mark.w ? mark.w : SIDE;
    I32 h = mark.h ? mark.h : SIDE;
    Snapshot();
    memcpy(before, pixels, AREA);
    for (I32 y = 0; y < h; y++) {
        for (I32 x = 0; x < w; x++) {
            I32 u = horizontal ? w - 1 - x : x;
            I32 v = horizontal ? y : h - 1 - y;
            pixels[(mark.y + y) * SIDE + mark.x + x] = before[(mark.y + v) * SIDE + mark.x + u];
        }
    }
    notice = horizontal ? "FLIPPED X" : "FLIPPED Y";
}

static U0 BeginStroke()
{
    start_x = cx;
    start_y = cy;
    if (tool == 'M') {
        dragging = true;
        Select(cx, cy);
        return;
    }
    if (!(doc.shown & (1 << layer))) {
        notice = "LAYER HIDDEN";
        return;
    }
    if (tool == 'F') {
        Flood();
        return;
    }
    dragging = true;
    Snapshot();
    if (tool == 'L') {
        memcpy(before, pixels, AREA);
    }
    pixels[cy * SIDE + cx] = tool == 'E' ? 0 : ink;
    notice = tool == 'E' ? "ERASE" : "DRAW";
}

static U0 Trace(I32 x, I32 y)
{
    if (tool == 'L') {
        memcpy(pixels, before, AREA);
        cx = start_x;
        cy = start_y;
        pixels[cy * SIDE + cx] = ink;
    }
    Stroke(x, y);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
