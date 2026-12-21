/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>

#include "protocol.h"

/* gui_receive and gui_wake (spec/abi/libgui-v1.md, "Using the library"), run by client.py: a wake from
 * another thread ends a blocking gui_receive with 0, a wake already waiting is taken with 0 and leaves
 * nothing for gui_poll, and a key the GUI posts ends a blocking gui_receive with its word. Prints
 * "WAKE KEY" when it waits for the key, then exits with 0, or the number of the check that failed. */

#define KEY_A 0x01010004u /* the press of HID key 4 */

static GuiWindow window;

/* gui_receive until it returns other than an input word, such as the focus the GUI posts at the open. */
static int32_t receive(bool wait)
{
    uint32_t word;
    int32_t got;

    while ((got = gui_receive(&window, &word, wait)) == 1) {
    }
    return got;
}

/* gui_poll until the port is empty: 0, or KERR_INVALID if it met a wake left behind. */
static int32_t emptied(void)
{
    uint32_t word;
    int32_t got;

    while ((got = gui_poll(&window, &word)) == 1) {
    }
    return got;
}

static void waker(void)
{
    TaskSleep(50);
    if (gui_wake(&window) != 0) {
        TaskExit(1);
    }
}

int main(void)
{
    uint32_t word = 0;

    if (gui_open(&window, "Wake", 64, 32) != 0 || gui_wake(NULL) != KERR_INVALID ||
        gui_receive(&window, NULL, false) != KERR_INVALID) {
        return 1;
    }
    int32_t id = TaskSpawnFn(waker, "waker", TASK_INTERACTIVE, 1);
    if (id < 0 || receive(true) != 0 || TaskWait(id) != 0 || emptied() != 0) {
        return 2; /* a thread's wake ends the wait, and nothing is left behind it */
    }
    if (gui_wake(&window) != 0 || emptied() != KERR_INVALID) {
        return 3; /* gui_poll takes a wake for an error */
    }
    if (gui_wake(&window) != 0 || receive(false) != 0 || emptied() != 0) {
        return 4; /* gui_receive takes it without blocking, and leaves the port empty */
    }
    Print("WAKE KEY\n");
    word = 0;
    while (word != KEY_A) {
        if (gui_receive(&window, &word, true) != 1) {
            return 5; /* the GUI's posts are words */
        }
    }
    return gui_close(&window) == 0 ? 0 : 6;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
