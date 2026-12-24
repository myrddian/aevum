/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <kernel.h>
#include <stdbool.h>
#include <stdint.h>

#include "aevum.h"

/* GFXCON, for tests/integration/kernel/console_switch.sh: a graphics program that the console
 * keys (spec/abi/kernel-v6.md#console-switching) switch away from and back to. Run from SHELL in
 * the background, it makes a console and starts a thread there, gfxcon, which takes raster 1 with
 * its own theme palette, and then waits for frames for ever. Each time it finds raster 0 shown, a text console, it says so on its
 * console, and each time raster 1 is back it checks that every one of those values is its own
 * again. The main task waits for the thread, which SHELL's kill ends. */

static uint32_t theme(int32_t i)
{
    return 0x00101010u * (uint32_t)i + 0x00010203u;
}

static void take_display(void)
{
    *AEVUM_MODE = 0;
    *AEVUM_VIDEO_RASTER = 1;
    for (int32_t i = 0; i < 16; i++) {
        PaletteSet(i, theme(i));
    }
}

static bool display_holds(void)
{
    bool same = *AEVUM_MODE == 0 && *AEVUM_VIDEO_RASTER == 1;

    for (int32_t i = 0; i < 16; i++) {
        same = same && AEVUM_PALETTE[i] == theme(i);
    }
    return same;
}

/* The thread: it counts the frames it waits for while a text console is shown, so "ran 1" means
 * it kept running all along. */
static void drawer(void)
{
    bool text = false;
    uint32_t frames = 0;

    if (GraphicsAcquire() != 0) {
        aevum_print("GFXCON no graphics\n");
        TaskExit(90);
    }
    take_display();
    aevum_print("GFXCON drawing\n");
    for (;;) {
        WaitFrame();
        if (!text && *AEVUM_VIDEO_RASTER == 0) {
            text = true;
            frames = 0;
            aevum_print("GFXCON text shown\n");
        } else if (text && *AEVUM_VIDEO_RASTER == 1) {
            text = false;
            aevum_print("GFXCON back, display %d ran %d\n", display_holds(), frames > 10u);
        }
        frames++;
    }
}

int main(void)
{
    int32_t console = ConCreate(0, 0);
    int32_t thread;

    ConChildren(console);
    thread = TaskSpawnFn(&drawer, "gfxcon", TASK_INTERACTIVE, 0);
    ConChildren(0);
    aevum_print("GFXCON console %d task %d\n", console, thread);
    TaskWait(thread);
    aevum_print("GFXCON ended\n");
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
