/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <kernel.h>

/* TERM's no-spin probe (tests/integration/gui/term_wait.py term_no_spin): prints SAME, then writes the
 * same four characters over it, yielding between writes, until q, so the console changes all the time
 * and no cell does. */

int main(void)
{
    Print("SAME\n");
    while (!KeyAvail() || GetChar() != 'q') {
        ConPutAt(0, 0, 'S', 7);
        TaskYield();
    }
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
