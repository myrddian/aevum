/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../gui/paint.HC"

// Draw one zoomed scanline per source row and repeat it down to the grid line.
static U0 Canvas()
{
    U32 line[64];
    I32 zoom = ZOOM;
    I32 words = zoom / 4;
    I32 prev = frame ? frame - 1 : doc.count - 1;
    Bool ghost = onion && !playing && doc.count > 1;
    for (I32 y = 0; y < SIDE; y++) {
        for (I32 x = 0; x < SIDE; x++) {
            I32 pos = y * SIDE + x;
            U8 colour = flat[frame][pos];
            if (!colour && !legacy) {
                colour = ghost && flat[prev][pos] ? 13 : ((x + y) & 1 ? 1 : 0);
            }
            U32 value = Solid(colour);
            __builtin_fillw(line + x * words, value, words);
            line[(x + 1) * words - 1] = (value & 0xffffffu) | 0x05000000u;
        }
        U8 *at = screen + (GRID_Y + zoom * y) * WIDTH + GRID_X;
        for (I32 r = 0; r < zoom - 1; r++) {
            __builtin_movew((U32 *)at, line, 64);
            at += WIDTH;
        }
        __builtin_fillw((U32 *)at, Solid(5), 64);
    }
    Border(GRID_X - 1, GRID_Y - 1, 257, 257, 13);
    if (mark.w && !playing) {
        I32 x = GRID_X + zoom * mark.x;
        I32 y = GRID_Y + zoom * mark.y;
        Border(x - 1, y - 1, zoom * mark.w + 1, zoom * mark.h + 1, 0);
        Border(x, y, zoom * mark.w - 1, zoom * mark.h - 1, 10);
    }
    if (OnGrid() && !playing) {
        Border(GRID_X + cx * zoom, GRID_Y + cy * zoom, zoom - 1, zoom - 1, 15);
        Border(GRID_X + cx * zoom + 1, GRID_Y + cy * zoom + 1, zoom - 3, zoom - 3, 0);
    }
}

static U0 Preview(I32 f, I32 x, I32 y, I32 width)
{
    I32 scale = width / SIDE;
    U8 line[64];
    for (I32 row = 0; row < SIDE; row++) {
        U8 *src = flat[f] + row * SIDE;
        if (scale == 1) {
            memcpy(line, src, SIDE);
        } else {
            for (I32 col = 0; col < SIDE; col++) {
                memset(line + col * scale, src[col], scale);
            }
        }
        for (I32 i = 0; i < scale; i++) {
            memcpy(screen + (y + row * scale + i) * WIDTH + x, line, width);
        }
    }
}

static U0 Controls()
{
    Box(0, 0, WIDTH, 35, 0);
    for (I32 i = 0; i < 24; i++) {
        I32 key = shortcuts[i];
        Bool on = key == tool || (key == ' ' && playing) || (key == 'O' && onion);
        I32 x = 4 + 60 * (i % 8);
        I32 y = rows[i / 8];
        U8 bg = on ? 10 : i == 7 || i == 15 ? 3 : 5;
        const U8 *s = labels[i];
        if (i == 16 && playing) {
            s = "STOP";
        }
        if (i == 21 && !(doc.shown & (1 << layer))) {
            s = "SHOW";
        }
        Box(x, y, 56, 24, bg);
        Text(x + 28 - 4 * strlen(s), y + 4, s, on ? 0 : 7, bg);
    }
}

static U0 Inspector()
{
    Text(288, 40, "PALETTE", 7, 1);
    U8 label[] = "INK 0";
    label[4] = digits[ink];
    Text(404, 40, label, 10, 1);
    for (I32 i = 0; i < 16; i++) {
        I32 x = INKS_X + 20 * (i % 8);
        I32 y = INKS_Y + 22 * (i / 8);
        Box(x, y, 16, 18, i);
        if (i == ink) {
            Border(x - 2, y - 2, 20, 22, 7);
            Border(x - 1, y - 1, 18, 20, 0);
        }
    }
    Text(288, 118, "PREVIEW", 7, 1);
    Text(400, 118, "1:1", 13, 1);
    Border(290, 138, 68, 68, 13);
    Border(398, 154, 36, 36, 13);
    Preview(frame, 292, 140, 64);
    Preview(frame, 416 - SIDE / 2, 172 - SIDE / 2, SIDE);
    if (legacy) {
        Text(288, 234, "SINGLE LAYER .PX", 10, 1);
        Text(288, 258, "T  EXPORT TILES", 7, 1);
        return;
    }
    static const U8 *names[] = {"1  BASE", "2  DETAIL", "3  OVERLAY"};
    for (I32 l = 0; l < LAYERS; l++) {
        I32 y = 224 + (2 - l) * 24;
        U8 bg = layer == l ? 12 : 0;
        Box(288, y, 188, 21, bg);
        Bool shown = (doc.shown & (1 << l)) != 0;
        Text(292, y + 2, shown ? "ON " : "OFF", layer == l ? 0 : shown ? 11 : 14, bg);
        Text(332, y + 2, names[l], layer == l ? 0 : 7, bg);
    }
}

static U0 Timeline()
{
    U8 label[] = "FRAME 1/1";
    label[6] += frame;
    label[8] = '0' + doc.count;
    Text(12, 370, label, 7, 0);
    Text(124, 370, SIDE == 32 ? "32 x 32" : SIDE == 8 ? "8 x 8" : "16 x 16", 13, 0);
    Text(236, 370, "SPACE PLAY", 7, 0);
    U8 time[] = "0000 MS";
    I32 ms = doc.ticks[frame] * 50;
    for (I32 d = 3; d >= 0; d--) {
        time[d] += ms % 10;
        ms /= 10;
    }
    if (time[0] == '0') {
        time[0] = ' ';
    }
    Text(416, 370, time, 10, 0);
    for (I32 f = 0; f < FRAMES; f++) {
        I32 x = 4 + f * 60;
        U8 bg = f == frame ? 10 : f < doc.count ? 5 : 1;
        Box(x, 392, 56, 72, bg);
        if (f < doc.count) {
            Preview(f, x + 12, 400, 32);
            U8 num[] = "01";
            num[1] += f;
            Text(x + 20, 440, num, f == frame ? 0 : 7, bg);
        }
    }
}

static U0 Draw(U8 *page)
{
    PaintPage(page);
    if (!playing) {
        Flatten(frame);
    }
    memset(page, 1, WIDTH * HEIGHT);
    Box(0, 366, WIDTH, HEIGHT - 366, 0);
    Controls();
    Inspector();
    Canvas();
    Timeline();
    Text(12, 480, notice, 10, 0);
    U32 n = strlen(path);
    Text(252, 480, revision != saved_revision ? "*" : " ", 14, 0);
    Text(264, 480, n > 26 ? path + n - 26 : path, 15, 0);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
