/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <kernel.h>

/* TERM's colour probe (tests/integration/gui/term.py term_colours): prints COLOURS on row 0, then
 * puts 18 attribute pairs on row 3, each as a full block (CP437 0xDB) and a space, so that the
 * block shows the pair's ink and the space its paper. Two pairs map to equal palette indices in
 * the Friendly theme, for the contrast rule. It ends on the first character it reads. The table
 * is the test's ATTRS. */

static const uint8_t attrs[18] = {0x40, 0x71, 0xa2, 0xd3, 0x04, 0x35, 0x66, 0x97, 0xc8,
                                  0xf9, 0x2a, 0x5b, 0x8c, 0xbd, 0xee, 0x1f, 0x90, 0xc1};

int main(void)
{
    Print("COLOURS\n");
    for (int32_t i = 0; i < 18; i++) {
        ConPutAt(2 * i, 3, 0xDB, attrs[i]);
        ConPutAt(2 * i + 1, 3, ' ', attrs[i]);
    }
    GetChar();
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
