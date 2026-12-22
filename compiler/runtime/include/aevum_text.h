/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef AEVUM_TEXT_H
#define AEVUM_TEXT_H

#include <aevum_gfxcore.h>

/* LIBTEXT v1. The font and runs outlive a draft. A returned mask borrows its
 * run's occupied region until submission, discard or loss. */
typedef uint32_t TextFont;
typedef uint32_t TextRun;

typedef struct {
    CoreView view;
    CoreRect area;
    uint32_t revision;
} TextMask;

AevumDeviceStatus text_open(CoreContext ctx, const uint8_t *rows, uint32_t lines, TextFont *out);
AevumDeviceStatus text_reload(TextFont font, const uint8_t *rows);
AevumDeviceStatus text_reserve(TextFont font, uint32_t capacity, TextRun *out);
AevumDeviceStatus text_set(TextRun run, const uint8_t *glyphs, uint32_t count);
AevumDeviceStatus text_measure(TextRun run, CoreRect *bounds);
AevumDeviceStatus text_revision(TextRun run, uint32_t *out);
AevumDeviceStatus text_draw(CoreFrame *frame, CoreView dst, TextRun run, int32_t x, int32_t y,
                             CoreInk ink);
AevumDeviceStatus text_mask(CoreFrame *frame, TextRun run, TextMask *out);
AevumDeviceStatus text_release(TextRun run);
AevumDeviceStatus text_close(TextFont font);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
