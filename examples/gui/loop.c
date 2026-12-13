/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

/* Save the starter in MUSIC first. Use this update loop alongside game drawing. */
#include "score.h"

#include <cons32.h>

static Score song;
static ScorePlayer player;

int main(void)
{
    if (!score_load(&song, "/WORK/TUNE.MUS") || snd_init()) {
        Print("Save /WORK/TUNE.MUS in MUSIC and check sound is available.\n");
        return 1;
    }
    if (!score_reserve(&player)) {
        snd_shutdown();
        return 1;
    }
    score_start(&player, &song);
    while (!EventAvail()) {
        score_tick(&player, &song);
        TaskSleep(10);
    }
    GetEvent();
    score_silence(&player);
    snd_shutdown();
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
