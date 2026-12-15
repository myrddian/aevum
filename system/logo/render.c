/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "paint.h"

/* The desktop studios share the console font masks and rectangle fills. */
typedef uint8_t U8;
typedef uint32_t U32;
typedef int I32;
typedef bool Bool;
typedef void U0;
#include "../gui/paint.HC"

void box(int x, int y, int w, int h, int colour)
{
    Box(x, y, w, h, colour);
}

void text(int x, int y, const char *s, int ink, int paper)
{
    Text(x, y, (const uint8_t *)s, ink, paper);
}

void digits(int x, int y, int n, int ink, int paper)
{
    char buf[24];
    format(n, buf);
    text(x, y, buf, ink, paper);
}

void tile(int x, int y, int w, const char *s, int colour, bool selected)
{
    Box(x, y, w, 26, colour);
    int left = x + (w - (int)strlen(s) * 8) / 2;
    text(left & ~3, y + 5, s, 1, colour);
    if (selected) {
        Border(x - 2, y - 2, w + 4, 30, 10);
    }
}

static void dot(int x, int y, int r, int colour)
{
    int half = 0;
    for (int row = r; row >= 0; row--) {
        while ((half + 1) * (half + 1) + row * row <= r * r) {
            half++;
        }
        int left = x - half < 0 ? 0 : x - half;
        int right = x + half >= WIDTH ? WIDTH - 1 : x + half;
        if (right < left) {
            continue;
        }
        if (y - row >= 32 && y - row < 352) {
            Box(left, y - row, right - left + 1, 1, colour);
        }
        if (row && y + row >= 32 && y + row < 352) {
            Box(left, y + row, right - left + 1, 1, colour);
        }
    }
}

void turtle(int x, int y, int angle, bool moving)
{
    int dx = sine(angle) / 1000, dy = -sine(90000 - angle) / 1000;
    int stride = moving && ((motion.left / 5) & 1) ? 2 : 0;
    for (int i = -1; i <= 1; i += 2) {
        for (int j = -1; j <= 1; j += 2) {
            int a = i * 6 + j * stride;
            int px = x + pixel(dx * a - dy * j * 8);
            int py = y + pixel(dy * a + dx * j * 8);
            dot(px, py, 3, 1);
            dot(px, py, 2, 11);
        }
    }
    int hx = x + pixel(dx * 11), hy = y + pixel(dy * 11);
    dot(hx, hy, 6, 1);
    dot(hx, hy, 5, 11);
    for (int i = -1; i <= 1; i += 2) {
        dot(hx + pixel(dx * 2 - dy * 2 * i), hy + pixel(dy * 2 + dx * 2 * i), 1, 1);
    }
    dot(x, y, 9, 1);
    dot(x, y, 8, 11);
    dot(x, y, 6, 3);
    dot(x, y, 3, 11);
}

void label(const char *s)
{
    const volatile uint8_t *rows = software_font();
    int x = 240 + pixel(sheet->t.x), y = 160 - pixel(sheet->t.y);
    while (*s && x < WIDTH) {
        int offset = (uint8_t)*s++ * 16;
        for (int row = 0; row < 16; row++) {
            int bits = rows[offset + row];
            for (int i = 0; i < 8; i++) {
                if (bits & (128 >> i)) {
                    mark(x + i, y + row);
                }
            }
        }
        x += 8;
    }
}

static void inspector(Turtle *t)
{
    int x = t->x > 0 ? 12 : 300;
    Box(x, 44, 168, 120, 1);
    text(x + 8, 52, "X", 12, 1);
    digits(x + 32, 52, t->x, 7, 1);
    text(x + 8, 70, "Y", 12, 1);
    digits(x + 32, 70, t->y, 7, 1);
    text(x + 8, 88, "Angle", 12, 1);
    digits(x + 64, 88, t->angle, 7, 1);
    text(x + 8, 106, t->pen == 0 ? "Up" : t->pen == 1 ? "Down" : "Erase", 11, 1);
    Box(x + 64, 108, 16, 12, t->ink);
    digits(x + 88, 106, t->ink * UNIT, 7, 1);
    text(x + 8, 124, "Mouse", 12, 1);
    digits(x + 64, 124, mouse_x * UNIT, 7, 1);
    digits(x + 112, 124, mouse_y * UNIT, 7, 1);
    text(x + 8, 142, vm.active, 10, 1);
}

void paper_view(void)
{
    memcpy(screen + 32 * WIDTH, sheet->ink, AREA);
    if (learning) {
        coach_draw();
    }
    Turtle *t = &sheet->t;
    if (t->visible) {
        int x = 240 + pixel(t->x), y = 160 - pixel(t->y);
        if (t->edge == WRAPPING) {
            x = wrap(x, WIDTH);
            y = wrap(y, PAPER);
        }
        if (x >= 0 && x < WIDTH && y >= 0 && y < PAPER) {
            turtle(x, 32 + y, t->angle, motion.kind == WALK);
        }
    }
    if (inspect && !learning && !vm.paused) {
        inspector(t);
    }
    if (vm.depth && !vm.prompt && !vm.paused) {
        Box(0, 32, WIDTH, 20, 1);
        text(12, 34, "Running", 10, 1);
        text(92, 34, "Line", 6, 1);
        digits(132, 34, vm.line * UNIT, 7, 1);
        text(196, 34, vm.active, 11, 1);
        if (vm.repeat) {
            text(328, 34, "Repeat", 6, 1);
            digits(388, 34, vm.repeat * UNIT, 7, 1);
        }
    }
}

static void menus(void)
{
    Box(0, 0, WIDTH, 32, 1);
    const int *pos = menu_positions();
    if (learning) {
        coach_bar();
    } else {
        text(8, 8, trial ? "Back" : "File", 11, 1);
        text(pos[1] + 8, 8, "Book", panel == BOOK ? 10 : 7, 1);
        text(pos[2] + 8, 8, "Editor", panel == EDIT ? 10 : 7, 1);
        text(pos[3] + 8, 8, trial ? "Keep" : "History", 7, 1);
        text(pos[4] + 8, 8, "Inspect", inspect ? 10 : 7, 1);
        if (!trial) {
            Box(328, 13, 6, 6, save_colour());
            text(340, 8, "My work", panel == GALLERY ? 10 : 7, 1);
            tile(420, 3, 56, "Learn", 10, false);
        }
    }
    if (focus >= 1 && focus <= 5) {
        Border(pos[focus - 1] + 2, 2, pos[focus] - pos[focus - 1] - 4, 28, 10);
    } else if (focus >= 10 && !trial) {
        int i = focus - 5;
        Border(pos[i] + 2, 2, pos[i + 1] - pos[i] - 4, 28, 10);
    }
}

static void bars(void)
{
    if (!vm.paused) {
        menus();
    }
    tile(8, 417, 64, vm.depth && !vm.paused ? "Pause" : "Run", 11, focus == 6);
    tile(84, 417, 60, "Step", 12, focus == 7);
    tile(156, 417, 64, "Stop", 14, focus == 8);
    tile(232, 417, 60, "Reset", 7, focus == 9);
    text(304, 422, "Walk", speed == 0 ? 10 : 7, 1);
    text(412, 422, "Instant", speed == 2 ? 10 : 7, 1);
    Box(348, 429, 52, 3, 6);
    Box(348 + 22 * speed, 422, 8, 16, 10);
}

static void conversation(void)
{
    int i = (project->log - project->scroll + ROWS) % ROWS;
    text(12, 354, project->messages[(i + ROWS - 1) % ROWS], 7, 1);
    text(12, 374, *notice ? notice : project->messages[i], *notice ? 10 : 7, 1);
    const char *s = vm.waiting ? answer : project->draft;
    int n = vm.waiting ? (int)strlen(answer) : project->cursor;
    int start = n;
    while (start && s[start - 1] != '\n' && n - start < 54) {
        start--;
    }
    char line[57];
    copy_text(line, s + start, sizeof line);
    char *end = strchr(line, '\n');
    if (end) {
        *end = 0;
    }
    text(12, 394, vm.waiting ? ">" : "?", 11, 1);
    text(32, 394, line, 7, 1);
    if (panel == DRAW && (!vm.depth || vm.waiting)) {
        Box(32 + 8 * (n - start), 409, 8, 2, 11);
    }
}

void render(uint8_t *page)
{
    PaintPage(page);
    Box(0, 352, WIDTH, HEIGHT - 352, 1);
    bars();
    if (panel == DRAW) {
        paper_view();
    } else if (panel == GALLERY) {
        Box(0, 32, WIDTH, PAPER, 1);
        gallery_view(screen);
    } else {
        pane();
    }
    conversation();
    if (vm.paused) {
        debug_draw();
    }
    if (standalone && mx >= 0 && my >= 0 && mx < WIDTH - 10 && my < HEIGHT - 15) {
        for (int i = 0; i < 14; i++) {
            Box(mx, my + i, 2 + i / 2, 1, 1);
            if (i > 1 && i < 13) {
                Box(mx + 1, my + i, i / 2, 1, 7);
            }
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
