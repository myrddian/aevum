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
 * test compares the two screens. A character after that closes the window. */
#define W 64
#define H 48
#define KEY 0

static GuiWindow window;
static uint8_t base[W * H];
static uint8_t expected[W * H];
static uint8_t source[W * H];
static uint32_t words[3][64];
static DlList lists[3] = {{words[0], 64, 0}, {words[1], 64, 0}, {words[2], 64, 0}};

static void images(void)
{
    for (int32_t y = 0; y < H; y++) {
        for (int32_t x = 0; x < W; x++) {
            base[y * W + x] = (uint8_t)(1 + (x / 4 + y / 4) % 6);
            source[y * W + x] = (x + y) % 3 ? (uint8_t)(10 + x % 4) : KEY;
        }
    }
}

static bool record(void)
{
    const uint8_t chars[3] = {'D', 'L', '!'};
    const uint8_t styles[3] = {1, 2, 1};
    return dl_clip(&lists[0], 0, 0, W, H) && dl_fill(&lists[0], 2, 2, 20, 10, 8) &&
           dl_style(&lists[0], 1, 7, 0) && dl_style(&lists[0], 2, 12, 5) &&
           dl_text(&lists[0], 4, 20, chars, styles, 3) && dl_copy(&lists[1], 0, 0, 24, 14, 36, 30) &&
           dl_pixels(&lists[2], 40, 2, 20, 20, KEY);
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
    int32_t got[3];

    images();
    if (!record() || gui_open(&window, "Draw", W, H) || !show(base)) {
        return 1;
    }
    memcpy(expected, base, sizeof expected);
    for (int32_t i = 0; i < 3; i++) {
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
    for (int32_t i = 0; i < 3; i++) {
        got[i] = gui_draw(&window, lists[i].words, lists[i].count, i == 1);
    }
    Print("DRAW DONE %d %d %d\n", got[0], got[1], got[2]);
    wait_key();
    return gui_close(&window);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
