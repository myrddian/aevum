/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_MAZE_CUTE_SCENE_H
#define AEVUM_MAZE_CUTE_SCENE_H

#include "lisp.h"

/* Sprite slots, painted in this order. Crumbs mark the tiles the robot has left. */
enum { CUTE_CRUMBS = 64, CUTE_STAR = CUTE_CRUMBS, CUTE_ROBOT, CUTE_SPRITES };

typedef enum { CUTE_READY, CUTE_PLAYING, CUTE_PAUSED, CUTE_FINISHED } CuteStatus;

/* Take the screen and prepare the scene. Call maze_cute_close even when this fails. */
bool maze_cute_setup(LispWorld *world, LispValue assets, uint32_t generation, uint32_t solved);
/* Show a square sprite of size x size tiles, centered on (x, y) in the maze. */
bool maze_cute_sprite(uint32_t slot, int32_t x, int32_t y, uint32_t tile, uint32_t size);
bool maze_cute_clear_crumbs(void);
bool maze_cute_status(CuteStatus status);
/* Draw the next picture and wait until it is on the screen. */
bool maze_cute_draw(void);
void maze_cute_close(void);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
