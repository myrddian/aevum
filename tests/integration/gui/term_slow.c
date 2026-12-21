/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <kernel.h>

/* A /BIN/TERM that opens no window for 9 s, past a reserved tile's 5 s, then ends
 * (term_boot.py term_slow_tile). */
int main(void)
{
    TaskSleep(9000);
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
