/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef RM_TILES_H
#define RM_TILES_H

#include <stdbool.h>
#include <stdint.h>

bool rm_atlas(const uint8_t *tiles, const uint8_t *gears, const uint32_t *palette);
void rm_tiles_set(const uint8_t *board);
void rm_tiles_restore(void);
void rm_tiles_sprite(int slot, int x, int y, int tile);
bool rm_tiles_present(uint32_t phase);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
