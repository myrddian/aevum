/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef CONS32_LIBTEXT_INTERNAL_H
#define CONS32_LIBTEXT_INTERNAL_H

#include "../libgfxcore/core_internal.h"
#include <cons32_text.h>

#define TEXT_COLUMNS 128u
#define TEXT_HEIGHT 16u
#define TEXT_LINE_BYTES (TEXT_COLUMNS * TEXT_HEIGHT)
#define TEXT_FONT_BYTES (256u * TEXT_HEIGHT)

typedef struct {
    CoreContext ctx;
    TextFont id;
    CoreResource resource[2];
    CoreView view[2];
    uint32_t epoch, copy, lines, frozen, runs;
    uint32_t used[256]; /* One bit per four-byte column group. */
    uint8_t rows[TEXT_FONT_BYTES];
} Font;

typedef struct Run {
    struct Run *next;
    Font *font;
    TextRun id;
    CoreView mask;
    CoreFence last;
    uint32_t revision, installed[2], count, capacity;
    uint32_t column, line, width;
    bool frozen;
    uint8_t glyphs[TEXT_COLUMNS];
    uint8_t *pixels;
} Run;

Font *text_find_font(TextFont id);
Run *text_find_run(TextRun id);
void text_invalidate(Font *font, bool reload);
void text_clear_runs(void);
Cons32DeviceStatus text_resident(Font *font);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
