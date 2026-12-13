/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef LOGO_PAINT_H
#define LOGO_PAINT_H
#include "studio.h"

void box(int x, int y, int w, int h, int colour);
void text(int x, int y, const char *s, int ink, int paper);
void digits(int x, int y, int n, int ink, int paper);
void tile(int x, int y, int w, const char *s, int colour, bool selected);
void pane(void);
void turtle(int x, int y, int angle, bool moving);
void paper_view(void);
#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
