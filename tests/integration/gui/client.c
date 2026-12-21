/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>

#include "protocol.h"

/* Exercise both the public API and the server's own validation via raw messages. */
static GuiWindow window;
static GuiConsole console;

static bool rejected(uint32_t type, void *payload, uint32_t bytes, int32_t expected)
{
    KMessage msg = {0};
    msg.type = type;
    msg.size = bytes;
    memcpy(msg.data, payload, bytes);
    return MsgSend(window.service, &msg, &msg) == 0 && !msg.size && (int32_t)msg.type == expected;
}

/* A separate task cannot close another task's pane, even with its exact handle. */
static void stranger(void)
{
    if (gui_console_close(&console) != KERR_INVALID ||
        gui_console_focus(&console) != KERR_INVALID ||
        !rejected(GUI_CLOSE, &window.handle, sizeof window.handle, KERR_INVALID)) {
        TaskExit(1);
    }
}

static bool arguments_visible(void)
{
    const char *text = "ARGV 3 /BIN/TST/ARGV first second";
    uint8_t cells[129];
    cells[128] = 0xA5;
    if (TaskWait(console.task) < 0 || ConCells(console.console, cells, 128) < 128 || cells[128] != 0xA5) {
        return false;
    }
    for (uint32_t i = 0; text[i]; i++) {
        if (cells[2 * i] != text[i]) {
            return false;
        }
    }
    return true;
}

static bool consoles(void)
{
    GuiConsole another = {0};
    GuiConsole stale;
    int32_t id;
    char too_long[257];

    memset(too_long, 'x', sizeof too_long);
    too_long[256] = 0;
    if (gui_console_open(NULL, "SHELL", NULL) != KERR_INVALID ||
        gui_console_open(NULL, NULL, too_long) != KERR_INVALID ||
        gui_console_open(NULL, "/BIN/NO-SUCH-APP", NULL) != KERR_NOT_FOUND ||
        !rejected(GUI_CONSOLE_OPEN, &window.handle, sizeof window.handle, KERR_INVALID) ||
        gui_console_open(&console, "/BIN/TST/ARGV", "first second") || console.console <= 3 ||
        console.task <= 0 || !arguments_visible()) {
        return false;
    }
    id = TaskSpawnFn(stranger, "foreign", TASK_INTERACTIVE, 1);
    if (id < 0 || TaskWait(id) != 0 || gui_console_open(&another, NULL, NULL) ||
        another.console == console.console || gui_console_focus(&console)) {
        return false;
    }
    stale = console;
    if (gui_console_close(&console) || gui_console_open(&console, NULL, NULL) ||
        gui_console_focus(&stale) != KERR_NOT_FOUND ||
        gui_console_close(&stale) != KERR_NOT_FOUND) {
        return false;
    }
    return gui_console_close(&console) == 0 && gui_console_close(&another) == 0;
}

/* Detach while the shell is still running. No stale control request should close it. */
static int detached(void)
{
    if (gui_console_open(&console, NULL, NULL)) {
        return 8;
    }
    GuiConsole stale = console;
    if (gui_console_detach(&console) || ShmMap(stale.control, 0, 1) ||
        gui_console_focus(&stale) != KERR_NOT_FOUND ||
        gui_console_close(&stale) != KERR_NOT_FOUND) {
        return 9;
    }
    return 0;
}

/* Leave a poisoned back page behind a tiny unaligned update. */
static int patches(void)
{
    if (gui_open(&window, "Patch", 64, 32)) {
        return 10;
    }
    memset(gui_pixels(&window), 1, 64 * 32);
    if (gui_present(&window)) {
        return 11;
    }
    uint8_t *page = gui_pixels(&window);
    memset(page, 8, 64 * 32);
    GuiPatch bad = {{window.handle, window.offset, 64 * 32}, 63, 0, 2, 1};
    if (!rejected(GUI_PRESENT_RECT, &bad, sizeof bad, KERR_INVALID) ||
        gui_present_rect(&window, 0, 0, 0, 1) != KERR_INVALID ||
        gui_present_rect(&window, 0x7fffffff, 0, 2, 1) != KERR_INVALID) {
        return 12;
    }
    int32_t rects[] = {0, 0, 2, 2, 63, 31, 2, 1};
    if (gui_present_pair(&window, rects) != KERR_INVALID || gui_pixels(&window) != page) {
        return 15;
    }
    bad.x = 0;
    bad.page.offset = GUI_HEADER_BYTES + 64 * 32;
    if (!rejected(GUI_PRESENT_RECT, &bad, sizeof bad, KERR_INVALID) ||
        gui_present_rect(&window, 3, 4, 5, 2) || gui_pixels(&window) != page) {
        return 13;
    }
    int32_t pair[] = {3, 4, 3, 2, 6, 4, 2, 2};
    if (gui_present_pair(&window, pair) || gui_pixels(&window) != page) {
        return 16;
    }
    memset(page, 12, 64 * 32);
    if (gui_present_rect(&window, 63, 31, 1, 1)) {
        return 14;
    }
    memset(page, 15, 64 * 32);
    while (gui_pixels(&window)) {
        TaskSleep(20);
    }
    return gui_close(&window);
}

static void paint(uint8_t colour)
{
    memset(gui_pixels(&window), colour, window.width * window.height);
    gui_present(&window);
}

/* The GUI refuses a surface for another window, a bad size or a handle that is in use. */
static bool surface_checks(void)
{
    GuiSurface s = {window.handle + 1000, window.handle, 400, 300};
    if (!rejected(GUI_SURFACE, &s, sizeof s, KERR_NOT_FOUND)) {
        return false;
    }
    s.old_handle = window.handle;
    s.width = 402;
    if (!rejected(GUI_SURFACE, &s, sizeof s, KERR_INVALID)) {
        return false;
    }
    s.width = 400;
    return rejected(GUI_SURFACE, &s, sizeof s, KERR_INVALID) && gui_resize(&window, 1028, 300) == KERR_INVALID &&
           gui_resize(&window, 400, GUI_KIT_H_MAX + 1) == KERR_INVALID;
}

/* The character d on the probe's console replaces the images twice in a row, with no desktop
 * frame between when DESKTOP is not showing. */
static void twice(void)
{
    int32_t first = gui_resize(&window, window.width, window.height);
    int32_t second = gui_resize(&window, window.width, window.height);
    Print("TWICE %d %d\n", first, second);
    paint(12);
}

/* A resizable window, w x h with a least body of 320 x least_h: each resize gets an image in 12. */
static int resizable(int32_t w, int32_t h, int32_t least_h)
{
    uint32_t event;
    int32_t got;
    if (gui_open_kit(&window, "Kit", 400, 300, 404, 200) != KERR_INVALID ||
        gui_open_kit(&window, "Kit", 1024, GUI_KIT_H_MAX + 1, 320, 200) != KERR_INVALID ||
        gui_open_kit(&window, "Kit", w, h, 320, least_h)) {
        return 20;
    }
    if (!surface_checks()) {
        return 21;
    }
    paint(8);
    Print("KIT READY\n");
    while ((got = gui_poll(&window, &event)) >= 0) {
        if (got == 0 && KeyAvail()) {
            if (GetChar() == 'd') {
                twice();
            }
        } else if (got == 0) {
            TaskSleep(10);
        } else if (event >> 24 == 0x0B) {
            int32_t w = (int32_t)(event & 0x7FF);
            int32_t h = (int32_t)(event >> 11 & 0x3FF);
            Print("RESIZE %d %d %d\n", w, h, gui_resize(&window, w, h));
            paint(12);
        }
    }
    return gui_close(&window);
}

/* A resizable window that the GUI refuses after the sizes pass, here for an events port that
 * already has a window, leaves the frame as it was rather than showing DESKTOP. */
static int kit_refused(void)
{
    GuiOpenKit kit = {0};
    if (gui_open(&window, "Fixed", 64, 32)) {
        return 40;
    }
    kit.events = window.events;
    kit.handle = window.handle;
    kit.width = 400;
    kit.height = 304;
    kit.min_w = 320;
    kit.min_h = 200;
    strcpy(kit.title, "Kit");
    bool ok = rejected(GUI_OPEN_KIT, &kit, sizeof kit, KERR_EXISTS);
    Print("KIT REFUSED %d\n", ok);
    return gui_close(&window) || !ok;
}

/* Sleeps through a burst of input, then prints the words it got in order: characters as they are, a
 * focus word as + (gained) or - (lost). It stops when no word has come for half a second. */
static int backlog(void)
{
    char seen[80];
    int32_t n = 0;
    int32_t idle = 0;
    uint32_t event;
    if (gui_open(&window, "Backlog", 64, 32)) {
        return 30;
    }
    paint(8);
    Print("BACKLOG READY\n");
    TaskSleep(1500);
    while (n < 79 && idle < 50) {
        int32_t got = gui_poll(&window, &event);
        if (got <= 0) {
            TaskSleep(10);
            idle++;
            continue;
        }
        idle = 0;
        if (event >> 24 == 7) {
            seen[n++] = (char)(event & 0x7F);
        } else if (event >> 24 == 0x0E) {
            seen[n++] = (event & 1) ? '+' : '-';
        }
    }
    seen[n] = 0;
    Print("BACKLOG %s\n", seen);
    return gui_close(&window);
}

/* A resizable window that sleeps through a burst of characters, more than its port and backlog
 * hold, and a close request after them, then takes what came and presents. It prints how many
 * characters it got, and EARLY if the close request was among them. It closes at the next close
 * request. */
static int stalled(void)
{
    uint32_t event;
    int32_t got;
    int32_t chars = 0;
    bool early = false;
    if (gui_open_kit(&window, "Stall", 400, 304, 320, 200)) {
        return 50;
    }
    paint(8);
    Print("STALL READY\n");
    TaskSleep(2000);
    while ((got = gui_poll(&window, &event)) > 0) {
        chars += event >> 24 == 7;
        early = early || event == 0x0D000000u;
    }
    paint(12);
    Print("STALL DRAINED %d%s\n", chars, early ? " EARLY" : "");
    while ((got = gui_poll(&window, &event)) >= 0) {
        if (got > 0 && event == 0x0D000000u) {
            Print("STALL CLOSE\n");
            return gui_close(&window);
        }
        TaskSleep(10);
    }
    return 51;
}

static GuiDraw draw;

/* Another task sends a well-formed list for the probe's window. */
static void draw_stranger(void)
{
    if (!rejected(GUI_DRAW, &draw, sizeof draw, KERR_INVALID)) {
        TaskExit(1);
    }
}

/* Type 17 refuses a range outside the window's command allocation or its 16 KiB, a list longer
 * than its range, the front image as the page and another task's window, and finds no closed one. */
static int draw_checks(void)
{
    uint32_t fill[6] = {2u | 6u << 16, 2, 2, 8, 4, 9};
    int32_t id;
    if (gui_open(&window, "Draw", 64, 32) || gui_draw(&window, fill, 6, false) ||
        gui_draw(&window, fill, 4097, false) != KERR_INVALID || gui_draw(&window, NULL, 0, false)) {
        return 60;
    }
    GuiDraw good = {window.handle, window.offset, {window.draw, 0, sizeof fill}, 0};
    draw = good;
    draw.list.handle = window.handle;
    if (!rejected(GUI_DRAW, &good, sizeof good, 0) || !rejected(GUI_DRAW, &draw, sizeof draw, KERR_INVALID)) {
        return 61;
    }
    /* A list longer than its range, then ranges past the 16 KiB or not of whole words. */
    static const uint32_t bad[4][2] = {{0, 16}, {0, GUI_DRAW_BYTES + 4}, {0, 6}, {GUI_DRAW_BYTES - 16, 24}};
    for (int32_t i = 0; i < 4; i++) {
        draw = good;
        draw.list.offset = bad[i][0];
        draw.list.size = bad[i][1];
        if (!rejected(GUI_DRAW, &draw, sizeof draw, KERR_INVALID)) {
            return 62 + i;
        }
    }
    draw = good;
    draw.page = GUI_HEADER_BYTES + (window.offset == GUI_HEADER_BYTES ? 64 * 32 : 0);
    if (!rejected(GUI_DRAW, &draw, sizeof draw, KERR_INVALID)) {
        return 66;
    }
    draw = good;
    id = TaskSpawnFn(draw_stranger, "foreign", TASK_INTERACTIVE, 1);
    if (id < 0 || TaskWait(id) != 0) {
        return 67;
    }
    draw.window = window.handle + 1000;
    /* Closing frees the command allocation on both sides. */
    if (!rejected(GUI_DRAW, &draw, sizeof draw, KERR_NOT_FOUND) || gui_close(&window) ||
        ShmMap(good.list.handle, 0, 4) || gui_open(&window, "Reopened", 64, 32) ||
        !rejected(GUI_DRAW, &good, sizeof good, KERR_NOT_FOUND)) {
        return 68;
    }
    return gui_close(&window);
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "draw")) {
        return draw_checks();
    }
    if (argc > 1 && !strcmp(argv[1], "kit")) {
        return resizable(400, 300, 200);
    }
    if (argc > 1 && !strcmp(argv[1], "kittall")) { /* the tallest images, then the tallest least body */
        return resizable(1024, GUI_KIT_H_MAX, 200);
    }
    if (argc > 1 && !strcmp(argv[1], "kitleast")) {
        return resizable(1024, GUI_KIT_H_MAX, GUI_KIT_H_MAX);
    }
    if (argc > 1 && !strcmp(argv[1], "kitrefused")) {
        return kit_refused();
    }
    if (argc > 1 && !strcmp(argv[1], "stall")) {
        return stalled();
    }
    if (argc > 1 && !strcmp(argv[1], "backlog")) {
        return backlog();
    }
    if (argc > 1 && !strcmp(argv[1], "patch")) {
        return patches();
    }
    if (argc > 1 && !strcmp(argv[1], "detach")) {
        return detached();
    }
    GuiWindow other = {0};
    if (gui_open(&window, "bad", 3, 1) != KERR_INVALID ||
        gui_open(&window, "Client probe", 64, 32) != 0 ||
        gui_open(&other, "duplicate", 64, 32) != KERR_EXISTS) {
        return 1;
    }
    if (!consoles()) {
        return 2;
    }
    KSharedRange range;
    range.handle = window.handle;
    range.offset = GUI_HEADER_BYTES;
    range.size = 64 * 32;
    if (!rejected(GUI_PRESENT, &range, sizeof range, KERR_INVALID)) {
        return 3;
    }
    range.offset = 0xfffffffcu;
    if (!rejected(GUI_PRESENT, &range, sizeof range, KERR_INVALID) ||
        !rejected(GUI_OPEN, &range, sizeof range, KERR_INVALID)) {
        return 4;
    }
    uint8_t *first = gui_pixels(&window);
    if (!first || gui_present(&window) || gui_pixels(&window) == first || gui_present(&window) ||
        gui_pixels(&window) != first) {
        return 5;
    }
    if (gui_close(&window) || ShmMap(range.handle, 0, 4) || gui_open(&window, "Reopened", 64, 32) ||
        !rejected(GUI_CLOSE, &range.handle, sizeof range.handle, KERR_NOT_FOUND)) {
        return 6;
    }
    return gui_close(&window);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
