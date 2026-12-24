/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef RM_RASTER_H
#define RM_RASTER_H

#include <aevum_gfx.h>
#include <stdbool.h>

extern bool rm_compact;
bool rm_raster_start(bool title);
bool rm_flush(void);
uint8_t rm_font_byte(uint32_t offset);
AevumDeviceStatus rm_font_load(uint32_t first, const uint8_t *data, uint32_t bytes);
AevumDeviceStatus rm_cells(uint32_t x, uint32_t y, const uint32_t *cells, uint32_t count);

/* The raster position of a pointer-move event. */
void rm_pointer(uint32_t event, int *x, int *y);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
