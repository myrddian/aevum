/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>

#include "drawlist.h"
#include "protocol.h"

/* Five windows in turn, each closed in the same desktop turn as its first draw list
 * (term_boot.py term_flash_textures). A task at system priority, above the desktop's, opens the
 * window, waits for the desktop to give it a texture, sends one FILL, which the desktop runs on the
 * GPU path with a fresh texture (GpuStart, retiring the old one), and closes it: the desktop's reply
 * to the list runs the task at once, so the close arrives in the same turn, as in draw_client.c. The
 * desktop must release both textures of each window. Prints FLASH DONE, or FLASH FAIL. */

#define FLASHES 5
#define W 160
#define H 48

static int32_t failed;

static void flash(void)
{
    GuiWindow w = {0};
    uint32_t words[16];
    DlList l = {words, 16, 0};

    if (gui_open(&w, "Flash", W, H)) {
        failed = 1;
        return;
    }
    TaskSleep(300);
    if (!dl_fill(&l, 2, 2, 40, 20, 9) || gui_draw(&w, l.words, l.count, false) || gui_close(&w)) {
        failed = 1;
    }
}

int main(void)
{
    for (int32_t i = 0; i < FLASHES && !failed; i++) {
        int32_t id = TaskSpawnFn(flash, "flash", TASK_SYSTEM, 1);
        /* Protected tasks cannot preempt the desktop at system priority.
         * Exercise the same sequence as a peer and force preemption in the supervisor fixture. */
        if (id == KERR_INVALID) {
            id = TaskSpawnFn(flash, "flash", TASK_INTERACTIVE, 1);
        }
        if (id < 0 || TaskWait(id) != 0) {
            failed = 1;
        }
    }
    Print(failed ? "FLASH FAIL\n" : "FLASH DONE\n");
    return failed;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
