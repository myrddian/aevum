/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../gui/paint.HC"

static U0 Number(I32 x, I32 y, I32 value, I32 width, U8 fg, U8 bg)
{
    U8 text[4];
    text[width] = 0;
    while (width) {
        text[--width] = '0' + value % 10;
        value /= 10;
    }
    Text(x, y, text, fg, bg);
}

static U0 Button(I32 i, I32 y, const U8 *label, U8 fg, U8 bg)
{
    I32 x = 4 + i * 60;
    Box(x, y, 56, 26, bg);
    Text(x + 28 - 4 * strlen(label), y + 5, label, fg, bg);
}

static U0 Transport()
{
    Button(0, 6, playing ? "LIVE" : "PLAY", 0, 11);
    Button(1, 6, "STOP", 7, 2);
    Button(2, 6, "UNDO", 7, 5);
    Button(3, 6, "REDO", 7, 5);
    Button(4, 6, "SAVE", 7, 3);
    Button(5, 6, "-BPM", 7, 5);
    Number(380, 11, song.bpm, 3, 10, 0);
    Button(7, 6, "+BPM", 7, 5);
    for (I32 t = 0; t < TRACKS; t++) {
        I32 x = 4 + t * 120;
        U8 bg = t == track ? colours[t] : 1;
        U8 fg = t == track ? 0 : colours[t];
        Box(x, 40, 116, 32, bg);
        Box(x, 40, 4, 32, colours[t]);
        Number(x + 12, 48, t + 1, 1, fg, bg);
        Text(x + 32, 48, wave_names[song.wave[t]], fg, bg);
        if (song.muted & (1 << t)) {
            Text(x + 80, 48, "OFF", fg, bg);
        }
    }
    Button(0, 78, "WAVE", 7, 5);
    Button(1, 78, "-VOL", 7, 5);
    Number(144, 83, song.level[track], 2, colours[track], 0);
    Button(3, 78, "+VOL", 7, 5);
    Button(4, 78, song.muted & (1 << track) ? "UNMUTE" : "MUTE", 7, 5);
    Button(5, 78, "-OCT", 7, 5);
    U8 range[] = "C3-B4";
    range[1] = '0' + low / 12 - 1;
    range[4] = range[1] + 1;
    Text(372, 83, range, 7, 0);
    Button(7, 78, "+OCT", 7, 5);
}

static U0 Keyboard()
{
    for (I32 r = 0; r < KEYS; r++) {
        I32 y = GRID_Y + r * ROW;
        U8 n = low + KEYS - 1 - r;
        Bool black = names[n % 12][1] != 0;
        U8 label[4];
        label[NoteName(label, n)] = 0;
        U8 bg = n == pitch ? colours[track] : black ? 0 : 7;
        Box(4, y, 56, ROW - 1, bg);
        Text(12, y, label, black && n != pitch ? 7 : 0, bg);
        Box(GRID_X, y, STEPS * COL, ROW - 1, black ? 0 : 1);
    }
    for (I32 i = 0; i < STEPS; i++) {
        I32 x = GRID_X + COL * i;
        Number(x + 4 + (i % 2) * 2, 116, i + 1, 2, i % 4 ? 7 : 10, 0);
        U8 shade = i % 4 ? 5 : 13;
        U8 *line = screen + GRID_Y * WIDTH + x;
        for (I32 r = 0; r < ROW * KEYS; r++) {
            *line = shade;
            line += WIDTH;
        }
    }
}

static U0 Notes(I32 t)
{
    U8 *row = &song.notes[t][bar * STEPS];
    U8 colour = song.muted & (1 << t) ? 13 : colours[t];
    for (I32 i = 0; i < STEPS; i++) {
        if (row[i] < low || row[i] >= low + KEYS) {
            continue;
        }
        I32 end = i + 1;
        while (end < STEPS && row[end] == HOLD) {
            end++;
        }
        I32 x = GRID_X + i * COL + 2;
        I32 y = GRID_Y + (low + KEYS - 1 - row[i]) * ROW;
        I32 w = (end - i) * COL - 3;
        if (t == track) {
            Box(x, y + 1, w, 13, colour);
            Box(x + 2, y + 3, 2, 9, 0);
        } else {
            Box(x, y + 6, w, 3, colour);
        }
    }
}

static U0 Footer()
{
    for (I32 i = 0; i < BARS; i++) {
        U8 label[] = "BAR 1";
        label[4] += i;
        if (i >= song.bars) {
            Button(i, 532, "+", 13, 1);
        } else {
            Button(i, 532, label, i == bar ? 0 : 7, i == bar ? colours[track] : 5);
        }
    }
    Button(4, 532, "-BAR", 7, 5);
    Button(5, 532, "+BAR", 7, 5);
    Button(6, 532, "COPY", 7, 5);
    Button(7, 532, "PASTE", 7, 5);
    U8 label[4];
    label[NoteName(label, pitch)] = 0;
    Text(8, 570, label, colours[track], 0);
    Text(52, 570, notice, 7, 0);
    Text(240, 570, memcmp(&song, &saved, sizeof(song)) ? "*" : " ", 14, 0);
    U32 n = strlen(path);
    Text(252, 570, n > 28 ? path + n - 28 : path, 15, 0);
}

// Keep a clean roll so the moving cursor only draws a stripe and a step number.
static U32 roll[WIDTH * HEIGHT / 4];
static I32 drawn_bar = -1;

static U0 DrawRoll()
{
    U8 *page = (U8 *)roll;
    PaintPage(page);
    __builtin_fillw((U32 *)page, 0, WIDTH * HEIGHT / 4);
    Transport();
    Keyboard();
    for (I32 t = 0; t < TRACKS; t++) {
        if (t != track) {
            Notes(t);
        }
    }
    Notes(track);
    Border(GRID_X + cursor * COL, GRID_Y + (low + KEYS - 1 - pitch) * ROW, COL, ROW, 7);
    Footer();
    drawn_bar = bar;
}

static U0 Draw(U8 *page)
{
    if (drawn_bar != bar) {
        DrawRoll();
    }
    PaintPage(page);
    __builtin_movew((U32 *)page, roll, WIDTH * HEIGHT / 4);
    if (playing && position / STEPS == bar) {
        I32 i = position % STEPS;
        I32 x = GRID_X + i * COL;
        Box(x, 112, COL, 24, 11);
        Number(x + 4 + (i % 2) * 2, 116, i + 1, 2, 0, 11);
        U8 *p = page + GRID_Y * WIDTH + GRID_X + position % STEPS * COL;
        for (I32 r = 0; r < ROW * KEYS; r++) {
            p[0] = 11;
            p[1] = 11;
            p += WIDTH;
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
