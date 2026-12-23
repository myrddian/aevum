/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */


#include <aevum.h>
#include <aevum_gui.h>
#include <kernel.h>
#include <string.h>

#define WIDTH 488
#define HEIGHT 596
#define PLAIN 2

/* A window that patches itself three seconds after a key, by when patches.py has minimised it, so that
 * the desktop takes all the patches in one frame. Together they do not fit in its packed upload, and
 * the tall one alone is a little too large for it. patches.py has the same rectangles and colours. */
static const int32_t patches[3][5] = {{4, 6, 56, 26, 9}, {64, 112, 84, 412, 10}, {52, 570, 188, 16, 12}};
static GuiWindow window;

static bool patch(const int32_t *r)
{
    uint8_t *page = gui_pixels(&window);

    if (!page) {
        return false;
    }
    for (int32_t y = 0; y < r[3]; y++) {
        memset(page + (r[1] + y) * WIDTH + r[0], r[4], (uint32_t)r[2]);
    }
    return gui_present_rect(&window, r[0], r[1], r[2], r[3]) == 0;
}

int main(void)
{
    uint32_t event = 0;
    int32_t got = 0;

    if (gui_open(&window, "Patches", WIDTH, HEIGHT)) {
        return 1;
    }
    memset(gui_pixels(&window), PLAIN, WIDTH * HEIGHT);
    if (gui_present(&window)) {
        return 1;
    }
    Print("PATCH READY\n");
    while (got >= 0 && event != (0x07000000u | 'p')) {
        TaskSleep(10);
        got = gui_poll(&window, &event);
    }
    TaskSleep(3000);
    for (int32_t i = 0; i < 3; i++) {
        if (!patch(patches[i])) {
            Print("PATCH FAILED %d\n", i);
            return 1;
        }
    }
    Print("PATCH SENT\n");
    while (gui_poll(&window, &event) >= 0) {
        TaskSleep(100);
    }
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
