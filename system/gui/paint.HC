/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../include/software_font.h"

// The pane is an indexed RAM image. Read the same 8 x 16 character rows as the
// console. Precompute the two word masks per row for fast opaque label draws.
static U8 *screen;
static U32 masks[256][2];
// Sample each glyph once per repaint. Legacy font RAM can change
// between frames. Reading it byte by byte requires 16 traps per letter.
static U32 glyph_words[256][4];
static U32 sampled[8];
static Bool ready;

static U32 Solid(U32 index)
{
    return index * 0x01010101u;
}

static U0 Box(I32 x, I32 y, I32 w, I32 h, U8 colour)
{
    U8 *line = screen + y * WIDTH + x;
    if (!((x | w) & 3)) {
        for (I32 i = 0; i < h; i++) {
            __builtin_fillw((U32 *)line, Solid(colour), w / 4);
            line += WIDTH;
        }
    } else {
        for (I32 i = 0; i < h; i++) {
            __builtin_fillb(line, colour, w);
            line += WIDTH;
        }
    }
}

static U0 Border(I32 x, I32 y, I32 w, I32 h, U8 colour)
{
    Box(x, y, w, 1, colour);
    Box(x, y + h - 1, w, 1, colour);
    U8 *at = screen + y * WIDTH + x;
    for (I32 i = 0; i < h; i++) {
        at[0] = colour;
        at[w - 1] = colour;
        at += WIDTH;
    }
}

static U0 Text(I32 x, I32 y, const U8 *s, U8 fg, U8 bg)
{
    const volatile U8 *rows = software_font();
    U32 paper = Solid(bg);
    U32 xor_ink = paper ^ Solid(fg);
    U32 *p = (U32 *)(screen + y * WIDTH + x);
    while (*s && x <= WIDTH - 8) {
        U32 code = *s++;
        const volatile U8 *bits = rows + code * 16;
        if (rows == CONS32_FONT_RAM) {
            U32 bit = 1u << (code & 31u);
            if (!(sampled[code / 32] & bit)) {
                for (I32 n = 0; n < 4; n++) {
                    glyph_words[code][n] = ((const volatile U32 *)bits)[n];
                }
                sampled[code / 32] |= bit;
            }
            bits = (const U8 *)glyph_words[code];
        }
        U32 *row = p;
        for (I32 i = 0; i < 16; i++) {
            U32 *m = masks[bits[i]];
            row[0] = paper ^ (xor_ink & m[0]);
            row[1] = paper ^ (xor_ink & m[1]);
            row += WIDTH / 4;
        }
        p += 2;
        x += 8;
    }
}

static U0 PaintPage(U8 *page)
{
    if (!ready) {
        for (U32 n = 0; n < 256; n++) {
            for (U32 bit = 0; bit < 8; bit++) {
                if (n & (128u >> bit)) {
                    masks[n][bit / 4] |= 255u << (8 * (bit % 4));
                }
            }
        }
        ready = true;
    }
    __builtin_fillw(sampled, 0, 8);
    screen = page;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
