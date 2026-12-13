/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef LOGO_TARGETS_H
#define LOGO_TARGETS_H

#include "logo.h"
#define CHALLENGES 6
enum { EMPTY, PARTIAL, EXTRA_INK, WRONG_COLOUR, ON_TARGET };
typedef struct {
    const char *name, *goal, *tip, *example;
} Challenge;

extern const Challenge games[CHALLENGES];
extern int targets[800], total, hits;
void set_target(int n);
int check_target(void);
#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
