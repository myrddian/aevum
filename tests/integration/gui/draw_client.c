/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>

#include "drawlist.h"
#include "protocol.h"
#include "software_font.h"

/* The draw probe (tests/integration/gui/draw.py). It runs FILL, STYLE and TEXT, COPY and KEYED lists
 * through its own dl_run into a copy of a base image and presents the result with present
 * rectangle, prints DRAW REF and waits for a character. It then presents the base again, sends the
 * same lists with gui_draw, the second with continues set, and prints DRAW DONE and each reply. The
 * test compares the two screens.
 *
 * A character then runs a step held open: a FILL of colour 30 that ends its step, then a FILL of 31
 * over it with continues set, and prints DRAW OPEN. The desktop must not show 31 while the step is
 * open (but, on the GPU path, does once its hold runs out). A character sends the last list, a FILL
 * of 32, and prints DRAW SHUT. A character then runs a step of lists sent slower than the desktop's
 * turns for 2 s (slow), which must hold the desktop once at most, and prints DRAW SLOW. A character
 * after that has a task of its own open a second window,
 * send it a list and close it at once, which the desktop takes in one turn, and prints DRAW CLOSED
 * with both replies and the exposes the first window got meanwhile: the texture retired just after a
 * list must not cost the desktop a lost frame, which exposes every window that draws lists. It then
 * prints the reply to a first list of the second window that named the first one's command
 * allocation, which another window has bound: KERR_BUSY (-6). A character then sends "AAAA" white
 * on black in a smooth style and, beside it, in a classic one, and prints DRAW FONTS with the reply.
 * A character then sends "AA" in six smooth styles of six (fg, bg) pairs, the first the same as
 * before, one more than the desktop's pool of shades holds, and prints DRAW POOL with the reply. A
 * character then sends "AA" in a seventh pair, which finds every pool pair shown by this window, and
 * prints DRAW PINNED. A last character closes the window.
 *
 * The fourth list is text for the desktop's tile program: a row of 17 style pairs, which sets slot 0
 * again mid-row, runs on two places of the 8-pixel grid, glyphs that a clip cuts through, and a FILL
 * and a COPY over text drawn before them. */
#define W 160
#define H 64
#define KEY 0
#define LISTS 4
#define WORDS 192
#define HOLD_WORDS 16

static GuiWindow window;
static uint8_t base[W * H];
static uint8_t expected[W * H];
static uint8_t source[W * H];
static uint32_t words[LISTS][WORDS];
static int32_t closed[3];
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

/* Sends one FILL over the FILL area of the first list, in the colour given. */
static int32_t fill(GuiWindow *w, uint8_t colour, bool continues)
{
    uint32_t hold[HOLD_WORDS];
    DlList l = {hold, HOLD_WORDS, 0};
    if (!dl_fill(&l, 2, 2, 20, 10, colour)) {
        return -1;
    }
    return gui_draw(w, l.words, l.count, continues);
}

/* A first list for w that names the probe window's command allocation, bound already: the desktop
 * answers KERR_BUSY and binds nothing, so w's own allocation binds after it. */
static int32_t squat(GuiWindow *w)
{
    KMessage msg = {0};
    GuiDraw request = {w->handle, w->offset, {window.draw, 0, 4}, 0};
    msg.type = GUI_DRAW;
    msg.size = sizeof request;
    memcpy(msg.data, &request, sizeof request);
    return MsgSend(w->service, &msg, &msg) == 0 ? (int32_t)msg.type : -100;
}

/* At system priority, above the desktop's: the desktop's reply to the list runs this task at once,
 * so its close reaches the desktop in the same turn as the list. */
static void close_task(void)
{
    GuiWindow other = {0};
    if (gui_open(&other, "Close", W, H)) {
        closed[0] = -100;
        return;
    }
    TaskSleep(300);
    closed[2] = squat(&other);
    closed[0] = fill(&other, 33, false);
    closed[1] = gui_close(&other);
}

/* Runs close_task, then returns how many exposes the probe's own window got meanwhile, or -1. */
static int32_t close_other(void)
{
    uint32_t event;
    int32_t exposes = 0;
    while (gui_poll(&window, &event) == 1) {
    }
    int32_t id = TaskSpawnFn(close_task, "closer", TASK_SYSTEM, 1);
    /* Protected tasks cannot preempt the desktop at system priority.
     * Exercise the same sequence as a peer and force preemption in the supervisor fixture. */
    if (id == KERR_INVALID) {
        id = TaskSpawnFn(close_task, "closer", TASK_INTERACTIVE, 1);
    }
    if (id < 0 || TaskWait(id) != 0) {
        return -1;
    }
    TaskSleep(300);
    while (gui_poll(&window, &event) == 1) {
        exposes += event == GUI_EVENT_EXPOSE;
    }
    return exposes;
}

/* A step that goes on for 2 s: a list of colour 40 + i with continues every 100 ms, slower than
 * the desktop's turns, then one of 60 that ends it. Returns the first failed reply, or 0. */
static int32_t slow(void)
{
    int32_t status = 0;
    for (int32_t i = 0; i < 20 && !status; i++) {
        status = fill(&window, (uint8_t)(40 + i), true);
        TaskSleep(100);
    }
    return status ? status : fill(&window, 60, false);
}

/* "AAAA" in style 4, smooth, at (8, 40) and in style 5, classic, at (88, 40), both 15 on 0. */
static int32_t fonts(void)
{
    uint32_t list[24];
    DlList l = {list, 24, 0};
    const uint8_t chars[4] = {'A', 'A', 'A', 'A'};
    const uint8_t smooth[4] = {4, 4, 4, 4};
    const uint8_t classic[4] = {5, 5, 5, 5};
    if (!dl_style_font(&l, 4, 15, 0, true) || !dl_style(&l, 5, 15, 0) || !dl_text(&l, 8, 40, chars, smooth, 4) ||
        !dl_text(&l, 88, 40, chars, classic, 4)) {
        return -100;
    }
    return gui_draw(&window, l.words, l.count, false);
}

/* "AA" at (8 + 16 i, 20) in smooth style 6 + i, colour 15 on i, for i from first to first + count - 1. */
static int32_t pool(int32_t first, int32_t count)
{
    uint32_t list[64];
    DlList l = {list, 64, 0};
    const uint8_t chars[2] = {'A', 'A'};
    for (int32_t i = first; i < first + count; i++) {
        const uint8_t styles[2] = {(uint8_t)(6 + i), (uint8_t)(6 + i)};
        if (!dl_style_font(&l, 6 + i, 15, (uint8_t)i, true) || !dl_text(&l, 8 + 16 * i, 20, chars, styles, 2)) {
            return -100;
        }
    }
    return gui_draw(&window, l.words, l.count, false);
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
    DlTarget target = {expected, W, H, source, software_font(), NULL, NULL, 0, 0};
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
    got[0] = fill(&window, 30, false);
    got[1] = fill(&window, 31, true);
    Print("DRAW OPEN %d %d\n", got[0], got[1]);
    wait_key();
    Print("DRAW SHUT %d\n", fill(&window, 32, false));
    wait_key();
    Print("DRAW SLOW %d\n", slow());
    wait_key();
    int32_t exposes = close_other();
    Print("DRAW CLOSED %d %d %d %d\n", closed[0], closed[1], exposes, closed[2]);
    wait_key();
    Print("DRAW FONTS %d\n", fonts());
    wait_key();
    Print("DRAW POOL %d\n", pool(0, 6));
    wait_key();
    Print("DRAW PINNED %d\n", pool(6, 1));
    wait_key();
    return gui_close(&window);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
