/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_TEST_LIBGFX_PROBE_H
#define AEVUM_TEST_LIBGFX_PROBE_H

#include <aevum.h>
#include <aevum_gfx.h>
#include <kernel.h>

#define OK(call) CHECK((call) == AEVUM_DEVICE_OK)
#define CHECK(value) do { if (!(value)) return __LINE__; } while (0)

/* Whether the program's arguments select a probe: all of them with no argument, else the ones
 * named. The names are sessions, fills, lines, blits and text. */
int32_t probe_selected(const char *name);

/* Presents what is drawn, prints "show NAME" and waits for the host to type an n. A program
 * cannot read the raster, so libgfx_pixels.py compares each picture with one that it draws. */
int32_t probe_show(const char *name);

int32_t probe_sessions(void);
int32_t probe_drawing(void);
int32_t probe_text(void);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
