/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_TEST_GFX_LEASE_H
#define CONS32_TEST_GFX_LEASE_H

#include "identity.h"

/* The two programs signal one another through unused colours. Each writes only its own
 * palette. Read the working value so a handshake need not take a vertical blank. */
#define SIGNAL 253u
#define FOREVER 0xffffffffu
#define PART(call) do { int32_t line = (call); if (line != 0) return line; } while (0)
enum { READY = 51, MERGE, SUBMITTED, SHOWN, RETURN, KILL, RELEASE, DISCARDED, REOPEN, BLOCKED, START };

static bool received(volatile uint32_t *palette, uint32_t value)
{
    uint32_t start = *CONS32_VIDEO_FRAME;

    while (palette[SIGNAL] != value) {
        if (*CONS32_VIDEO_FRAME - start > 120u) {
            return false;
        }
        TaskYield();
    }
    return true;
}

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
