/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CREATE_CART_H
#define CREATE_CART_H

/* One update per game frame. Arrow keys or WASD, plus Space. */
enum { LEFT, RIGHT, UP, DOWN, FIRE };
void update(void);
int btn(int key);
int tap(int key);
int ticks(void);

/* Map coordinates are cells (20 x 15). A read outside returns wall tile 1. */
int tile(int x, int y);
void put(int x, int y, int id);
int count(int id);

/* Slots 0..31, art 0..3. Pixel playfield 160 x 120. Frame -1 animates.
 * Draw each visible sprite on every update. */
void spr(int slot, int art, int x, int y, int frame);
void tone(int midi);
void banner(const char *text);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
