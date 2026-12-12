/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef CONS32_TEXT_H
#define CONS32_TEXT_H

#include <cons32_gfxcore.h>

/* LIBTEXT v1. The font and runs outlive a draft. A returned mask borrows its
 * run's occupied region until submission, discard or loss. */
typedef uint32_t TextFont;
typedef uint32_t TextRun;

typedef struct {
    CoreView view;
    CoreRect area;
    uint32_t revision;
} TextMask;

Cons32DeviceStatus text_open(CoreContext ctx, const uint8_t *rows, uint32_t lines, TextFont *out);
Cons32DeviceStatus text_reload(TextFont font, const uint8_t *rows);
Cons32DeviceStatus text_reserve(TextFont font, uint32_t capacity, TextRun *out);
Cons32DeviceStatus text_set(TextRun run, const uint8_t *glyphs, uint32_t count);
Cons32DeviceStatus text_measure(TextRun run, CoreRect *bounds);
Cons32DeviceStatus text_revision(TextRun run, uint32_t *out);
Cons32DeviceStatus text_draw(CoreFrame *frame, CoreView dst, TextRun run, int32_t x, int32_t y,
                             CoreInk ink);
Cons32DeviceStatus text_mask(CoreFrame *frame, TextRun run, TextMask *out);
Cons32DeviceStatus text_release(TextRun run);
Cons32DeviceStatus text_close(TextFont font);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
