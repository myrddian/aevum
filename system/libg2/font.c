/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"
#include "../include/software_font.h"
#include "atlas.h"

#include <string.h>

/* Cache each glyph on first use after open or g2_font_reload (libgfx-v3
 * ruling L10). Compact reads the built-in rows in guest memory. */

#define GLYPHS 256u

static uint8_t font[GLYPHS * G2_GLYPH_ROWS];
static uint32_t loaded[GLYPHS / 32u];

const volatile uint8_t *g2_font_source(void)
{
    return software_font();
}

void g2_font_reset(void)
{
    memset(loaded, 0, sizeof(loaded));
}

const uint8_t *g2_font_rows(uint32_t glyph)
{
    uint8_t *rows = font + (glyph & (GLYPHS - 1u)) * G2_GLYPH_ROWS;
    uint32_t bit = 1u << (glyph & 31u);

    glyph &= GLYPHS - 1u;
    if ((loaded[glyph / 32u] & bit) == 0) {
        const volatile uint8_t *source = software_font() + glyph * G2_GLYPH_ROWS;
        for (uint32_t row = 0; row < G2_GLYPH_ROWS; row++) {
            rows[row] = source[row];
        }
        loaded[glyph / 32u] |= bit;
    }
    return rows;
}

/* Refresh both atlas copies from the selected font. */
Cons32DeviceStatus g2_font_reload(void)
{
    if (!g2_state.open || g2_state.owner != TaskId()) {
        return CONS32_DEVICE_INVALID;
    }
    g2_font_reset();
    g2_atlas_changed();
    return CONS32_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
