/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>

#include "drawlist.h"
#include "protocol.h"
#include "software_font.h"

/* The draw probe (tests/integration/gui/draw.py). It runs FILL, STYLE and TEXT, COPY and KEYED lists
 * through its own dl_run into a copy of a base image and presents the result with present
 * rectangle, prints DRAW REF and waits for a character. It then presents the base again, sends the
 * same lists with gui_draw, the second with continues set, and prints DRAW DONE and each reply. The
 * test compares the two screens. A character after that closes the window.
 *
 * The fourth list is text for the desktop's tile program: a row of 17 style pairs, which sets slot 0
 * again mid-row, runs on two places of the 8-pixel grid, glyphs that a clip cuts through, and a FILL
 * and a COPY over text drawn before them. */
#define W 160
#define H 64
#define KEY 0
#define LISTS 4
#define WORDS 192

static GuiWindow window;
static uint8_t base[W * H];
static uint8_t expected[W * H];
static uint8_t source[W * H];
static uint32_t words[LISTS][WORDS];
static DlList lists[LISTS] = {{words[0], WORDS, 0}, {words[1], WORDS, 0}, {words[2], WORDS, 0}, {words[3], WORDS, 0}};

static void images(void)
{
    for (int32_t y = 0; y < H; y++) {
        for (int32_t x = 0; x < W; x++) {
            base[y * W + x] = (uint8_t)(1 + (x / 4 + y / 4) % 6);
            source[y * W + x] = (x + y) % 3 ? (uint8_t)(10 + x % 4) : KEY;
        }
    }
}

/* Sixteen glyphs in slots 0 to 15, then slot 0 set again for a seventeenth on the same row. */
static bool styled_row(DlList *l)
{
    uint8_t chars[16];
    uint8_t styles[16];
    for (int32_t k = 0; k < 16; k++) {
        chars[k] = (uint8_t)('A' + k);
        styles[k] = (uint8_t)k;
        if (!dl_style(l, k, (uint8_t)(20 + k), (uint8_t)(40 + k))) {
            return false;
        }
    }
    return dl_text(l, 4, 46, chars, styles, 16) && dl_style(l, 0, 3, 9) &&
           dl_text(l, 4 + 8 * 16, 46, chars, styles, 1);
}

static bool text_list(DlList *l)
{
    const uint8_t chars[6] = {'g', 'W', '#', 'q', 'M', 'j'};
    const uint8_t styles[6] = {1, 2, 1, 3, 2, 1};
    return dl_style(l, 1, 7, 0) && dl_style(l, 2, 12, 5) && dl_style(l, 3, 2, 14) &&
           dl_text(l, 67, 5, chars, styles, 3) && dl_text(l, 98, 2, chars, styles, 6) &&
           dl_clip(l, 102, 9, 37, 11) && dl_text(l, 97, 6, chars, styles, 6) &&
           dl_clip(l, 0, 0, W, H) && dl_fill(l, 74, 8, 9, 5, 4) && dl_text(l, 75, 10, chars + 2, styles, 3) &&
           dl_copy(l, 67, 5, 40, 16, 110, 26) && styled_row(l);
}

static bool record(void)
{
    const uint8_t chars[3] = {'D', 'L', '!'};
    const uint8_t styles[3] = {1, 2, 1};
    return dl_clip(&lists[0], 0, 0, W, H) && dl_fill(&lists[0], 2, 2, 20, 10, 8) &&
           dl_style(&lists[0], 1, 7, 0) && dl_style(&lists[0], 2, 12, 5) &&
           dl_text(&lists[0], 4, 20, chars, styles, 3) && dl_copy(&lists[1], 0, 0, 24, 14, 36, 30) &&
           dl_pixels(&lists[2], 40, 2, 20, 20, KEY) && text_list(&lists[3]);
}

static void wait_key(void)
{
    while (!KeyAvail()) {
        TaskSleep(10);
    }
    GetChar();
}

static bool show(const uint8_t *image)
{
    memcpy(gui_pixels(&window), image, W * H);
    return gui_present_rect(&window, 0, 0, W, H) == 0;
}

int main(void)
{
    DlTarget target = {expected, W, H, source, software_font()};
    int32_t bounds[4];
    int32_t got[LISTS];

    images();
    if (!record() || gui_open(&window, "Draw", W, H) || !show(base)) {
        return 1;
    }
    memcpy(expected, base, sizeof expected);
    for (int32_t i = 0; i < LISTS; i++) {
        if (dl_run(&target, lists[i].words, lists[i].count, bounds)) {
            return 2;
        }
    }
    if (!show(expected)) {
        return 3;
    }
    Print("DRAW REF\n");
    wait_key();
    if (!show(base)) {
        return 4;
    }
    memcpy(gui_pixels(&window), source, sizeof source);
    for (int32_t i = 0; i < LISTS; i++) {
        got[i] = gui_draw(&window, lists[i].words, lists[i].count, i == 1);
    }
    Print("DRAW DONE %d %d %d %d\n", got[0], got[1], got[2], got[3]);
    wait_key();
    return gui_close(&window);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
