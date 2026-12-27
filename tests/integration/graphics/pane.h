/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_TEST_PANE_H
#define AEVUM_TEST_PANE_H

#include <aevum.h>
#include <aevum_gfx.h>
#include <kernel.h>

/* The pane test (pane.c and pane_clipped.c): a 64 x 32 surface, which the parent's ConSurface
 * gave, and checks that return the failing line. */
#define W 64
#define H 32
#define CHECK(value) do { if (!(value)) return __LINE__; } while (0)
#define OK(call) CHECK((call) == AEVUM_DEVICE_OK)
#define REFUSED(call) CHECK((call) == AEVUM_GFX_REFUSED)
#define AT(x, y) surface[(y) * W + (x)]

extern uint8_t *surface;

/* Row r of a character in the font that the libraries draw with. */
uint32_t pane_font_row(char character, uint32_t r);
int32_t pane_scrolls(void);
int32_t pane_clipped(void);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
