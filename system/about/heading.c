/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "about.h"

#include "../include/software_font.h"

typedef struct {
    KitObject base;
    const char *text;
} AboutHeading;

/* One row of a glyph, each run of set pixels as one rectangle. */
static void draw_row(KitCanvas *canvas, int32_t x, int32_t y, uint8_t bits)
{
    int32_t start = 0;

    while (start < KIT_GLYPH_W) {
        int32_t end = start;
        while (end < KIT_GLYPH_W && (bits & (0x80u >> end))) {
            end++;
        }
        if (end > start) {
            KitRect run = {x + start * ABOUT_SCALE, y, (end - start) * ABOUT_SCALE, ABOUT_SCALE};
            kit_fill(canvas, run, KIT_ROLE_INK);
        }
        start = end + 1;
    }
}

static void heading_draw(KitObject *self, KitCanvas *canvas)
{
    const volatile uint8_t *font = software_font();
    const char *text = ((AboutHeading *)self)->text;

    for (int32_t i = 0; text && text[i]; i++) {
        const volatile uint8_t *rows = font + (uint8_t)text[i] * KIT_GLYPH_H;
        for (int32_t r = 0; r < KIT_GLYPH_H; r++) {
            draw_row(canvas, self->area.x + i * KIT_GLYPH_W * ABOUT_SCALE, self->area.y + r * ABOUT_SCALE, rows[r]);
        }
    }
}

static int32_t heading_set(KitObject *self, uint32_t property, const KitValue *value)
{
    if (property != KIT_PROP_TEXT) {
        return KIT_NO_PROPERTY;
    }
    ((AboutHeading *)self)->text = value->text;
    return 0;
}

const KitClassTable about_heading_class = {
    KIT_OBJECT_V2, "AboutHeading", sizeof(AboutHeading), 0, 0, 0, 0, heading_draw, 0, 0, heading_set, 0};

static void rule_draw(KitObject *self, KitCanvas *canvas)
{
    KitRect line = {self->area.x, self->area.y + self->area.h / 2 - 1, self->area.w, 1};

    kit_fill(canvas, line, KIT_ROLE_DARK);
    line.y++;
    kit_fill(canvas, line, KIT_ROLE_LIGHT);
}

const KitClassTable about_rule_class = {
    KIT_OBJECT_V2, "AboutRule", sizeof(KitObject), 0, 0, 0, 0, rule_draw, 0, 0, 0, 0};

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
