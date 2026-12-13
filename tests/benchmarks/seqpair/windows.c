/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "pair.h"

#include <stdio.h>

/* Narrow replay of the compact MiSTer RUN scheduler for the NPC loop.
 * All reads are first RAM presentations. SOUND_BITS is nonzero but
 * auxiliary traffic is quiet. No data return or pin timing is modelled. */
enum { PHASES = 8, AGE_LIMIT = 63, DUE = 54, BUSY = 8, GAP_LIMIT = 998 };

typedef struct {
    uint32_t age, remaining, chip, tick, commands, last[2], longest;
} Windows;

static void memory_edge(Windows *w, bool read)
{
    uint32_t phase = ++w->tick % PHASES;
    /* Include the trailing interval even when neither chip refreshes.
     * Begin with both chips freshly refreshed, a favourable assumption. */
    for (uint32_t i = 0; i < 2; i++) {
        uint32_t silence = w->tick - w->last[i];
        if (silence > w->longest) {
            w->longest = silence;
        }
    }
    bool slot = phase == 5 || phase == 6;
    bool refresh = !w->remaining && slot && w->age >= DUE && !read;
    if (refresh) {
        w->last[w->chip] = w->tick;
        w->chip ^= 1;
        w->commands++;
        w->age = 0;
    } else if (phase == 0 && w->age < AGE_LIMIT) {
        w->age++;
    }
    if (w->remaining) {
        w->remaining--;
    } else if (read || refresh) {
        w->remaining = BUSY;
    }
}

void refresh_windows(const bool *reads, uint32_t edges, uint32_t guard)
{
    uint32_t trials = 0, overdue = 0, longest = 0, minimum = UINT32_MAX;
    for (uint32_t age = 0; age <= AGE_LIMIT; age++) {
        for (uint32_t held = 0; held <= BUSY; held++) {
            Windows w = {.age = age, .remaining = held};
            for (uint32_t clock = 0; clock < edges * PHASES; clock++) {
                memory_edge(&w, reads[clock / PHASES]);
            }
            trials++;
            overdue += w.longest > GAP_LIMIT;
            if (w.longest > longest) {
                longest = w.longest;
            }
            if (w.commands < minimum) {
                minimum = w.commands;
            }
        }
    }
    printf("compact slot replay guard=%u min_commands=%u longest_silence=%u overdue=%u/%u\n", guard,
           minimum, longest, overdue, trials);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
