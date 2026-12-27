/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <aevum_compact.h>
#include <kernel.h>

// Run both programs from the shipped disk while the desktop drains PCM into SDL.
U0 KernelMain()
{
    I32 player = TaskRun("/DEMO/COPPER", TASK_BACKGROUND);
    I32 synth;

    if (player < 0) {
        return;
    }
    TaskSleep(400);
    if (*AEVUM_COMPACT_CONTROL(0) != (AEVUM_CHANNEL_PLAY | AEVUM_COMPACT_LOOP) || TaskKill(player) != 0) {
        return;
    }
    synth = TaskRun("/DEMO/SYNTH", TASK_BACKGROUND);
    if (synth < 0) {
        return;
    }
    TaskSleep(400);
    if ((*AEVUM_VOICE_CONTROL(5) & AEVUM_VOICE_SYNC) == 0 ||
        *AEVUM_SOUND_FILTER_CUTOFF == 0 || TaskKill(synth) != 0) {
        return;
    }
    if (FileWrite("/SOUND.OK", (U8 *)"OK\n", 3) == 0) {
        asm { HALT }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
