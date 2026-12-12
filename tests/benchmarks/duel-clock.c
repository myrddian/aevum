/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../integration/kernel/libgfx/checkpoint.h"

/* Same replay as the timed duel. Give it one simulation tick per iteration
 * so differences in startup, scheduling and publication cannot move the ball.
 * restart reads the clock first, then each loop reads it before advancing.
 * gfxdiff settles both machines at each barrier before it composes them. */
static uint32_t duel_clock(void)
{
    static uint32_t reads;
    uint32_t n = reads++;
    if (n == 0) {
        return 0;
    }
    if (n > 1) {
        gfx_checkpoint(n - 1);
    }
    if (n == 602) {
        gfx_checkpoints_end();
    }
    return ((n - 1) * 1000u + 59u) / 60u;
}

#define TimeMs duel_clock
#include "replay.c"

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
