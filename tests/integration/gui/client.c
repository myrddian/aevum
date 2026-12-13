/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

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
    uint8_t cells[128];
    if (TaskWait(console.task) < 0 || ConCells(console.console, cells, sizeof cells) < 128) {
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

int main(int argc, char **argv)
{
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
