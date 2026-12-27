/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_TEST_PAUSE_H
#define AEVUM_TEST_PAUSE_H

#include <kernel.h>

/* Waits for the host to type an n (keys 'n' in session.sh), so the suite can read the screen
 * while the program stands still. V2 has no mailbox to do this with. */
static void probe_pause(void)
{
    while (GetChar() != 'n') {
    }
}

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
