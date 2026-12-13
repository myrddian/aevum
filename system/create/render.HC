/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

static U0 Button(I32 x, I32 y, I32 w, const U8 *s, U8 bg, U8 fg)
{
    Box(x, y, w, 28, bg);
    I32 inset = (w - strlen(s) * 8) / 2;
    Text(x + (inset & ~3), y + 6, s, fg, bg);
}

static U0 Chrome()
{
    static const U8 *tabs[] = {"F1 CODE", "F2 MAP", "F3 ART", "F4 LOG", "F5 RUN", "F6 SAVE"};
    Box(0, 0, WIDTH, 40, 0);
    for (I32 i = 0; i < 6; i++) {
        U8 bg = tab == i ? 10 : i == 4 ? 11 : i == 5 ? 3 : 5;
        Button(8 + i * 80, 6, 76, tabs[i], bg, tab == i || i == 4 ? 0 : 7);
    }
    Box(0, 564, WIDTH, 36, 0);
    Text(8, 574, notice, 10, 0);
    Text(264, 574, Modified() ? "*" : " ", 14, 0);
    Text(280, 574, name, 7, 0);
}

static U0 Number(I32 x, I32 y, I32 n, U8 fg, U8 bg)
{
    U8 str[5];
    I32 i = 4;
    str[4] = 0;
    do {
        str[--i] = '0' + n % 10;
        n /= 10;
    } while (n && i);
    Text(x + 8 * i, y, str + i, fg, bg);
}

static I32 FindLine(I32 row)
{
    I32 at = 0;
    while (row-- > 0 && at < length) {
        at = End(at);
        if (at < length) {
            at++;
        }
    }
    return at;
}

static U0 Listing()
{
    I32 line = 0;
    for (I32 i = 0; i < caret; i++) {
        if (source[i] == '\n') {
            line++;
        }
    }
    I32 col = caret - Start(caret);
    if (line < top || line >= top + ROWS) {
        top = line < top ? line : line - ROWS + 1;
    }
    if (col < offset || col >= offset + COLS) {
        offset = col < COLS ? 0 : col - COLS + 1;
    }
    Highlight();
    Text(12, 44, code_path, 10, 1);
    Text(104, 44, "CTRL+Z UNDO   CTRL+C/X/V LINE   F5 PLAY", 12, 1);
    Box(4, 64, WIDTH - 8, 480, 0);
    I32 at = FindLine(top);
    for (I32 r = 0; r < ROWS && at <= length; r++) {
        I32 y = 64 + 16 * r;
        I32 end = End(at);
        U8 bg = selected ? 3 : line == top + r ? 1 : 0;
        Number(8, y, top + r + 1, 13, 0);
        if (bg) {
            Box(48, y, COLS * 8, 16, bg);
        }
        SourceLine(at, end, y, bg);
        at = end + 1;
    }
    Box(48 + (col - offset) * 8, 64 + 16 * (line - top), 2, 16, 10);
}

static U0 Preview(const U8 *src, I32 side, I32 x, I32 y, I32 scale)
{
    U8 line[64];
    I32 w = side * scale;
    for (I32 v = 0; v < side; v++) {
        for (I32 u = 0; u < side; u++) {
            __builtin_fillb(line + u * scale, *src++, scale);
        }
        for (I32 k = 0; k < scale; k++) {
            __builtin_moveb(screen + (y + v * scale + k) * WIDTH + x, line, w);
        }
    }
}

static U0 Palette(I32 y)
{
    for (I32 i = 0; i < TILES; i++) {
        I32 x = 8 + 30 * i;
        U8 label[] = "0";
        label[0] = hex[i];
        Preview(world.tiles[i], 8, x + 2, y + 2, 3);
        Border(x, y, 28, 28, i == brush ? 10 : 5);
        Text(x + 8 + i % 2 * 2, y + 30, label, brush == i ? 10 : 7, 1);
    }
}

static U0 MapView()
{
    static U8 scaled[TILES][8][24];
    Text(8, 44, "WORLD.DAT    20 x 15        LEFT PAINT   RIGHT ERASE", 12, 1);
    for (I32 i = 0; i < TILES; i++) {
        for (I32 v = 0; v < 8; v++) {
            for (I32 u = 0; u < 8; u++) {
                __builtin_fillb(scaled[i][v] + u * 3, world.tiles[i][v * 8 + u], 3);
            }
        }
    }
    for (I32 y = 0; y < MAP_H; y++) {
        for (I32 v = 0; v < 8; v++) {
            U8 *row = screen + (68 + y * 24 + v * 3) * WIDTH + 8;
            for (I32 x = 0; x < MAP_W; x++) {
                U8 *line = scaled[world.map[y][x]][v];
                __builtin_movew((U32 *)(row + x * 24), (U32 *)line, 6);
            }
            __builtin_movew((U32 *)(row + WIDTH), (U32 *)row, 120);
            __builtin_movew((U32 *)(row + WIDTH * 2), (U32 *)row, 120);
        }
    }
    Border(7, 67, 482, 362, 13);
    Palette(442);
    Text(8, 500, "0-F BRUSH   Z UNDO   F3 LOAD TILES OR SPRITES", 7, 1);
    Text(8, 526, "GEM RUN   ARROWS MOVE   COLLECT PINK GEMS   Q RETURN", 10, 1);
}

static U0 Assets()
{
    Text(8, 52, "SPRITE BANKS   SELECT A SLOT TO REPLACE", 12, 1);
    for (I32 i = 0; i < BANKS; i++) {
        I32 x = 8 + i * 120;
        U8 label[] = "SPR 0";
        label[4] += i;
        Art *a = &world.art[i];
        Box(x, 82, 116, 112, 0);
        Border(x, 82, 116, 112, i == bank ? 10 : 5);
        if (a->frames) {
            Preview(a->pixels[0], a->side, x + 24, 92, 64 / a->side);
        }
        Text(x + 36, 166, label, i == bank ? 10 : 7, 0);
    }
    Art *a = &world.art[bank];
    for (I32 f = 0; f < a->frames; f++) {
        Preview(a->pixels[f], a->side, 16 + f * 60, 206, 32 / a->side);
    }
    Text(8, 260, "TILES   SELECT THE FIRST DESTINATION", 12, 1);
    Palette(286);
    Text(8, 348, world.song.magic ? "MUSIC   SCORE LOADED" : "MUSIC   NO SCORE", 11, 1);
    Text(8, 382, "TYPE A PATH THEN CLICK AN IMPORT BUTTON", 7, 1);
    Text(8, 406, "8X8 SPR / TIL      PIXEL SPR      MUSIC MUS", 13, 1);
    Box(8, LOAD_Y - 24, 480, 24, 0);
    Text(16, LOAD_Y - 20, file, replace_path ? 12 : 7, 0);
    Box(16 + strlen(file) * 8, LOAD_Y - 20, 2, 16, 10);
    Button(8, 470, 116, "LOAD TILES", 5, 7);
    Button(128, 470, 116, "LOAD SPRITE", 3, 7);
    Button(248, 470, 116, "LOAD MUSIC", 5, 7);
    Button(368, 470, 116, "NO MUSIC", 5, 7);
    Text(8, 524, "ART IS COPIED INTO WORLD.DAT ON SAVE", 7, 1);
}

static U0 Report()
{
    Text(8, 54, "BUILD LOG    F1 RETURN TO SOURCE", 10, 1);
    I32 y = 84;
    for (I32 i = 0; i < 18 && y < 508; i++) {
        U8 *s = log_rows[i];
        if (!*s) {
            continue;
        }
        U8 row[61];
        I32 n = strlen(s);
        memcpy(row, s, n > 60 ? 60 : n);
        row[n > 60 ? 60 : n] = 0;
        Text(8, y, row, 7, 1);
        y += 16;
        if (n > 60) {
            Text(8, y, s + 60, 7, 1);
            y += 16;
        }
    }
    Text(8, 524, "ESC CLOSE STUDIO   CTRL+S SAVE   F5 BUILD AND RUN", 12, 1);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
