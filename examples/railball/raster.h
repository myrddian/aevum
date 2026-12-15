/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef RAILBALL_RASTER_H
#define RAILBALL_RASTER_H

#include "railball.h"
#include <cons32_gfx.h>

/* Compact draws the same art into the buffered 640 raster. */
extern bool arena_raster;
bool raster_open(void);
bool raster_close(void);
bool raster_begin(void);
bool raster_tiles(const uint8_t *tiles, const uint8_t *poses, uint32_t bytes, const uint16_t *map);
Cons32DeviceStatus raster_color(uint32_t index, uint32_t rgb);
Cons32DeviceStatus raster_fill(int x, int y, int w, int h, uint32_t color);
bool raster_label(int x, int y, const char *text, uint32_t fg, uint32_t bg);
bool raster_scroll(int x, int y);
bool arena_sprite(uint32_t slot, const Cons32GfxSprite *sprite);
bool arena_disable(uint32_t slot, uint32_t count);
bool raster_show(void);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
