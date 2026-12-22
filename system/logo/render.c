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

void screen_now(Screen *out)
{
    memset(out, 0, sizeof *out);
    out->panel = panel;
    out->entries = project->entries;
    out->files = file_count;
    out->pictures = picture_count();
    out->learning = learning;
    out->trial = trial;
    out->solved = solved;
    out->running = vm.depth > 0;
    out->paused = vm.paused;
    out->session = session;
    out->draft = project->draft[0] != 0;
    out->reference = lesson >= LESSONS;
    out->replacing = pending == REPLACE;
    out->paper_only = watch_hidden();
    out->last = last_challenge();
}

/* The action of the bar position that Tab has reached, or 0. */
static int outlined_action(void)
{
    static const int own[] = {0,          ACT_FILE, ACT_BOOK, ACT_EDITOR, ACT_HISTORY, ACT_INSPECT,
                              ACT_RUN,    ACT_STEP, ACT_STOP, ACT_RESET,  ACT_MY_WORK, ACT_LEARN};
    static const int example_top[] = {ACT_LEAVE, ACT_BOOK, ACT_EDITOR, ACT_KEEP, ACT_INSPECT};
    static const int learn_top[] = {ACT_LEAVE, ACT_HINT, ACT_RETRY, ACT_EDITOR, ACT_CHALLENGE};
    if (trial && focus >= 1 && focus <= 5) {
        return learning ? learn_top[focus - 1] : example_top[focus - 1];
    }
    return own[focus];
}

/* A name in the top bar is yellow while what it opens is showing. */
static bool showing(int action)
{
    return (action == ACT_BOOK && panel == BOOK) || (action == ACT_MY_WORK && panel == GALLERY) ||
           (action == ACT_EDITOR && panel == EDIT && !learning) ||
           (action == ACT_INSPECT && inspect);
}

static void centred(const Control *c, int y, const char *s, int ink, int paper)
{
    int left = c->x + (c->w - (int)strlen(s) * 8) / 2;
    text(left & ~3, y, s, ink, paper);
}

/* Most of the top bar is names on the dark background. Three buttons are filled. While a program
 * runs, every button waits in one muted colour. */
static void top_button(const Control *c, bool waiting)
{
    if (c->action == ACT_MY_WORK) {
        Box(328, 13, 6, 6, save_colour());
    }
    if (waiting) {
        centred(c, c->y, c->name, 13, 1);
        centred(c, c->y + 16, c->key, 13, 1);
        return;
    }
    if (c->action == ACT_LEARN || c->action == ACT_CHALLENGE || c->action == ACT_WATCH) {
        Box(c->x, c->y, c->w, c->h, c->colour);
        centred(c, c->y, c->name, 1, c->colour);
        centred(c, c->y + 16, c->key, 1, c->colour);
        return;
    }
    centred(c, c->y, c->name, showing(c->action) ? 10 : c->colour, 1);
    centred(c, c->y + 16, c->key, 6, 1);
}

/* The two dark rows on top keep the hint line's descenders off the button. */
static void bottom_button(const Control *c)
{
    Box(c->x, c->y, c->w, c->h, c->colour);
    centred(c, c->y, c->name, 1, c->colour);
    centred(c, c->y + 16, c->key, 1, c->colour);
    Box(c->x, c->y, c->w, 2, 1);
}

static void speed_slider(const Control *c)
{
    text(304, c->y, "Walk", speed == 0 ? 10 : 7, 1);
    text(412, c->y, "Instant", speed == 2 ? 10 : 7, 1);
    Box(348, c->y + 8, 52, 3, 6);
    Box(348 + 22 * speed, c->y + 2, 8, 14, 10);
    text(364, c->y + 16, c->key, 6, 1); /* under the line, not the whole control */
}

/* These are one line high, so the key goes beside the name where there is room. */
static void screen_button(const Control *c, bool chosen)
{
    int colour = chosen ? 10 : c->colour;
    int name = (int)strlen(c->name) * 8, both = name + 12 + (int)strlen(c->key) * 8;
    Box(c->x, c->y, c->w, c->h, colour);
    if (!*c->key || both + 16 > c->w) {
        centred(c, c->y + 5, c->name, 1, colour);
        return;
    }
    int left = (c->x + (c->w - both) / 2) & ~3;
    text(left, c->y + 5, c->name, 1, colour);
    text(left + name + 12, c->y + 5, c->key, 1, colour);
}

/* No button is red, and white parts the red from the button. The three pixels fit in the blank rows
 * above the name and below the key. */
static void outline(const Control *c)
{
    static const int colours[] = {8, 8, 7};
    for (int i = 0; i < 3; i++) {
        Border(c->x + i, c->y + i, c->w - 2 * i, c->h - 2 * i, colours[i]);
    }
}

/* The top bar keeps its place during a run. Its buttons are not in the list then, because they
 * cannot be used, so take them from the same screen at rest. */
static void waiting_bar(const Screen *now)
{
    Screen rest = *now;
    Control list[MAX_CONTROLS];
    rest.running = false;
    int count = list_controls(&rest, list);
    for (int i = 0; i < count; i++) {
        if (list[i].y == TOP_BAR) {
            top_button(&list[i], true);
        }
    }
}

void draw_controls(void)
{
    Screen now;
    Control list[MAX_CONTROLS];
    screen_now(&now);
    int count = list_controls(&now, list), outlined = outlined_action();
    char hint[58];
    strcpy(hint, screen_hint(&now));
    if (now.running && !now.paused) {
        waiting_bar(&now);
    }
    for (int i = 0; i < count; i++) {
        const Control *c = &list[i];
        if (c->y == TOP_BAR) {
            top_button(c, false);
        } else if (c->action == ACT_SPEED) {
            speed_slider(c);
        } else if (c->y == BOTTOM_BAR) {
            bottom_button(c);
        } else {
            screen_button(c, panel == FILES && i == choice);
        }
        if (c->action == outlined) {
            outline(c);
            strcpy(hint, c->hint);
            strcat(hint, "   Enter: press   Esc: back");
        }
    }
    text(12, 400, hint, 6, 1);
}

static void conversation(void)
{
    int i = (project->log - project->scroll + ROWS) % ROWS;
    text(12, 352, project->messages[(i + ROWS - 1) % ROWS], 7, 1);
    text(12, 368, *notice ? notice : project->messages[i], *notice ? 10 : 7, 1);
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
    text(12, 384, vm.waiting ? ">" : "?", 11, 1);
    text(32, 384, line, 7, 1);
    if (panel == DRAW && (!vm.depth || vm.waiting)) {
        Box(32 + 8 * (n - start), 398, 8, 2, 11);
    }
}

void render(uint8_t *page)
{
    PaintPage(page);
    Box(0, 0, WIDTH, 32, 1);
    Box(0, 352, WIDTH, HEIGHT - 352, 1);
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
    draw_controls();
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
