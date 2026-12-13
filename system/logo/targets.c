/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "targets.h"

const Challenge games[CHALLENGES] = {
    {"Up to the sky", "Draw a line 60 steps up.", "FD walks forward. Type FD 60 and press Enter.",
     "FD 60"},
    {"Around the bend", "Walk up 60, turn right and walk 80.",
     "RT 90 turns a square corner. Try it after FD 60.", "FD 60 RT 90 FD 80"},
    {"Jump the stream", "Draw 30, skip 20, then draw 30 more.",
     "PU lifts your pen. Walk across the gap. PD draws again.", "FD 30 PU FD 20 PD FD 30"},
    {"A tiny window", "Draw a square with four sides of 60.",
     "Try one side and one turn. REPEAT 4 [ ... ] does four.", "REPEAT 4 [FD 60 RT 90]"},
    {"Three stairs", "Draw 3 steps, each 30 up and 30 right.",
     "After moving right, turn left to face up again.", "REPEAT 3 [FD 30 RT 90 FD 30 LT 90]"},
    {"Green frames", "Draw green squares of 40 and 80. Use ink 3.",
     "SETPC 3 picks green. A square ends where it started.",
     "SETPC 3 REPEAT 4 [FD 40 RT 90] REPEAT 4 [FD 80 RT 90]"}};

int targets[800], total, hits;
static int level;
static uint8_t mask[AREA / 8];

static void segment(int x, int y, int dx, int dy, int length)
{
    for (int i = 0; i <= length; i++) {
        int p = (160 - y - dy * i) * WIDTH + 240 + x + dx * i;
        int bit = 1 << (p & 7);
        if (!(mask[p / 8] & bit)) {
            mask[p / 8] |= bit;
            targets[total++] = p;
        }
    }
}

static void square(int n)
{
    segment(0, 0, 0, 1, n);
    segment(0, n, 1, 0, n);
    segment(n, n, 0, -1, n);
    segment(n, 0, -1, 0, n);
}

void set_target(int n)
{
    memset(mask, 0, sizeof mask);
    level = n;
    total = hits = 0;
    if (n <= 1) {
        segment(0, 0, 0, 1, 60);
        if (n == 1) {
            segment(0, 60, 1, 0, 80);
        }
    } else if (n == 2) {
        segment(0, 0, 0, 1, 30);
        segment(0, 50, 0, 1, 30);
    } else if (n == 3) {
        square(60);
    } else if (n == 4) {
        for (int i = 0; i < 90; i += 30) {
            segment(i, i, 0, 1, 30);
            segment(i, i + 30, 1, 0, 30);
        }
    } else {
        square(40);
        square(80);
    }
}

/* Compare the actual marked pixels, independent of the turtle, hint overlay
 * and the spelling or order of commands. A blank trip with PU cannot pass. */
int check_target(void)
{
    hits = 0;
    bool wrong = false;
    for (int i = 0; i < total; i++) {
        int p = targets[i];
        if (sheet->marks[p / 8] & (1 << (p & 7))) {
            if (sheet->ink[p] == sheet->t.paper || (level == 5 && sheet->ink[p] != 3)) {
                wrong = true;
            } else {
                hits++;
            }
        }
    }
    for (int i = 0; i < AREA / 8; i++) {
        if (sheet->marks[i] & ~mask[i]) {
            return EXTRA_INK;
        }
    }
    if (wrong) {
        return WRONG_COLOUR;
    }
    return hits == total ? ON_TARGET : hits ? PARTIAL : EMPTY;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
