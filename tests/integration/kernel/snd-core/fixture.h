/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_SND_FIXTURE_H
#define AEVUM_SND_FIXTURE_H

#include <stdbool.h>
#include <aevum.h>
#include <aevum_compact.h>
#include <aevum_snd.h>
#include <kernel.h>

#define LOOPING (AEVUM_CHANNEL_PLAY | AEVUM_COMPACT_LOOP) /* CONTROL of a looping sample */

#define CHECK(expression) do { \
    if (!(expression)) { \
        Print("snd: check failed at %s:%d\n", __FILE__, __LINE__); \
        return false; \
    } \
} while (0)

bool check_samples(void);
bool check_voices(void);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
