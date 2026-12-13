/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <cons32_gui.h>
#include <string.h>

/* A little palette inspector. Hover to pick a colour, Space rotates, T opens a shell.
 * Render directly into the next shared page. Neither graphics nor console ownership changes. */
#define COLS 4
#define SIDE 48
#define WIDTH (COLS * SIDE)
#define HEIGHT (4 * SIDE)

static GuiWindow window;
static int32_t selected = -1;
static uint32_t shift;

static int32_t draw(void)
{
    uint8_t *pixels = gui_pixels(&window);
    if (!pixels) {
        return KERR_NOT_FOUND;
    }
    memset(pixels, 0, WIDTH * HEIGHT);
    for (int32_t i = 0; i < 16; i++) {
        uint8_t *tile = pixels + (i / COLS) * SIDE * WIDTH + (i % COLS) * SIDE;
        for (int32_t y = 2; y < SIDE - 2; y++) {
            uint8_t *row = tile + y * WIDTH;
            if (i == selected) {
                memset(row + 2, 7, SIDE - 4);
            }
            if (y >= 5 && y < SIDE - 5) {
                memset(row + 5, (i + shift) % 16, SIDE - 10);
            }
        }
    }
    return gui_present(&window);
}

static int32_t interact(void)
{
    bool dirty = true;
    for (;;) {
        uint32_t event;
        int32_t got = gui_poll(&window, &event);
        if (got < 0) {
            return got;
        }
        if (!got) {
            if (dirty) {
                int32_t result = draw();
                if (result && result != KERR_BUSY) {
                    return result;
                }
                dirty = result != 0;
            }
            TaskSleep(10);
        } else if (event >> 24 == 2) {
            uint32_t x = event & 1023u;
            uint32_t y = (event >> 10) & 1023u;
            int32_t next = x < WIDTH && y < HEIGHT ? (int32_t)(y / SIDE * COLS + x / SIDE) : -1;
            dirty = dirty || selected != next;
            selected = next;
        } else if (event >> 24 == 7) {
            if ((event & 255u) == 'q' || (event & 255u) == 'Q') {
                return 0;
            }
            if ((event & 255u) == 't' || (event & 255u) == 'T') {
                int32_t status = gui_console_open(NULL, NULL, NULL);
                if (status < 0) {
                    Print("Cannot open a console (%d)\n", status);
                }
            }
            if ((event & 255u) == ' ') {
                shift = (shift + 1) % 16;
                dirty = true;
            }
        }
    }
}

int main(void)
{
    int32_t result = gui_open(&window, "Swatches  T console  Q close", WIDTH, HEIGHT);
    if (result != 0) {
        Print("Swatches needs a GUI session (%d)\n", result);
        return 1;
    }
    result = interact();
    while (gui_close(&window) == KERR_BUSY) {
        TaskSleep(10);
    }
    return result == 0 || result == KERR_NOT_FOUND ? 0 : 2;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
