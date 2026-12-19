/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <kernel.h>

/* TERM's history probe (tests/integration/gui/term.py term_history, term_flood_history): prints 60
 * numbered lines, L000 to L059, then reads characters: f prints the next 200 in one go, q ends it,
 * and any other is ignored, so that a key that returns TERM to live output changes nothing. */

static int32_t next;

static void lines(int32_t count)
{
    for (int32_t i = 0; i < count; i++, next++) {
        Print("L%c%c%c\n", '0' + next / 100 % 10, '0' + next / 10 % 10, '0' + next % 10);
    }
}

int main(void)
{
    int32_t c;

    lines(60);
    while ((c = GetChar()) != 'q') {
        if (c == 'f') {
            lines(200);
        }
    }
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
