/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "table_state.h"

#include <string.h>

#define EDGE 1 /* the sunken frame */

/* The rows' area, inside the frame and under the headings, with the scroll bar's strip. */
KitRect kit_table_body(const KitTable *t)
{
    KitRect a = t->base.area;
    int32_t head = t->column_count ? TABLE_HEAD_H : 0;

    return (KitRect){a.x + EDGE, a.y + EDGE + head, a.w - 2 * EDGE, a.h - 2 * EDGE - head};
}

int32_t kit_table_shown(const KitTable *t)
{
    int32_t n = kit_table_body(t).h / TABLE_ROW_H;
    return n > 0 ? n : 1;
}

bool kit_table_overflows(const KitTable *t)
{
    return t->count > kit_table_shown(t);
}

int32_t kit_table_column_at(const KitTable *t, int32_t i, int32_t *width)
{
    KitRect a = kit_table_body(t);
    int32_t left = a.w - (kit_table_overflows(t) ? TABLE_BAR_W : 0);
    int32_t x = a.x;

    for (int32_t j = 0; j < t->column_count; j++) {
        left -= t->columns[j].width;
    }
    left = left > 0 ? left : 0;
    for (int32_t j = 0; j < i; j++) {
        x += t->columns[j].width ? t->columns[j].width : left;
    }
    *width = t->columns[i].width ? t->columns[i].width : left;
    return x;
}

static void text(KitCanvas *canvas, KitRect a, const char *s, bool right, uint8_t ink, uint8_t paper)
{
    int32_t length = (int32_t)strlen(s);
    int32_t room = a.w > 0 ? a.w / KIT_GLYPH_W : 0;
    int32_t n = length > room ? room : length;
    int32_t x = right ? a.x + a.w - n * KIT_GLYPH_W : a.x;

    kit_text_styled(canvas, x, a.y, s, n, canvas->theme->role[ink], canvas->theme->role[paper], true);
    if (n < length && n > 0) {
        /* A mark that the text goes on. */
        kit_fill(canvas, (KitRect){a.x + a.w - 3, a.y + 12, 2, 2}, ink);
    }
}

static void draw_row(const KitTable *t, KitCanvas *canvas, int32_t row, int32_t y)
{
    KitRect a = kit_table_body(t);
    KitTableRow r = {0};
    bool chosen = row == t->selected;
    int32_t width = a.w - (kit_table_overflows(t) ? TABLE_BAR_W : 0);
    uint8_t paper = row == t->marked ? KIT_ROLE_ACCENT
                    : !chosen        ? KIT_ROLE_PANE
                    : t->active      ? KIT_ROLE_SELECT
                                     : KIT_ROLE_CHIP;
    uint8_t ink = paper == KIT_ROLE_PANE ? KIT_ROLE_PANE_INK : KIT_ROLE_SELECT_INK;

    t->source(t->base.owner, row, &r);
    if (paper != KIT_ROLE_PANE) {
        kit_fill(canvas, (KitRect){a.x, y, width, TABLE_ROW_H}, paper);
    }
    int32_t x = a.x + TABLE_PAD + r.depth * KIT_ICON_SIZE;
    if (r.twist != KIT_TWIST_NONE) {
        kit_icon(canvas, x, y + 1, r.twist == KIT_TWIST_OPEN ? KIT_ICON_TREE_OPEN : KIT_ICON_TREE_SHUT, false);
    }
    x += r.tree ? KIT_ICON_SIZE : 0;
    if (r.icon != KIT_ICON_NONE) {
        kit_icon(canvas, x, y + 1, r.icon, r.dim);
    }
    x += KIT_ICON_SIZE + TABLE_PAD;
    for (int32_t i = 0; i < (t->column_count ? t->column_count : 1); i++) {
        KitRect cell = {x, y + 1, a.x + width - TABLE_PAD - x, KIT_GLYPH_H};
        if (t->column_count) {
            int32_t w;
            int32_t left = kit_table_column_at(t, i, &w);
            int32_t start = i ? left + TABLE_PAD : x;
            cell = (KitRect){start, y + 1, left + w - TABLE_PAD - start, KIT_GLYPH_H};
        }
        if (r.cell[i]) {
            text(canvas, cell, r.cell[i], t->column_count && t->columns[i].right, ink, paper);
        }
    }
}

static void draw_headings(const KitTable *t, KitCanvas *canvas)
{
    KitRect a = kit_table_body(t);

    kit_bevel(canvas, (KitRect){a.x, a.y - TABLE_HEAD_H, a.w, TABLE_HEAD_H}, true);
    for (int32_t i = 0; i < t->column_count; i++) {
        int32_t w;
        int32_t x = kit_table_column_at(t, i, &w);
        int32_t start = i ? x + TABLE_PAD : x + 2 * TABLE_PAD + KIT_ICON_SIZE;

        if (i) {
            kit_fill(canvas, (KitRect){x, a.y - TABLE_HEAD_H + 3, 1, TABLE_HEAD_H - 6}, KIT_ROLE_DARK);
        }
        text(canvas, (KitRect){start, a.y - TABLE_HEAD_H + 2, x + w - TABLE_PAD - start, KIT_GLYPH_H},
             t->columns[i].title, false, KIT_ROLE_INK, KIT_ROLE_FACE);
        if (i == t->sorted) {
            int32_t end = start + ((int32_t)strlen(t->columns[i].title) + 1) * KIT_GLYPH_W;
            uint32_t arrow = t->descending ? KIT_ICON_ARROW_DOWN : KIT_ICON_ARROW_UP;
            kit_icon(canvas, end, a.y - TABLE_HEAD_H + 2, arrow, false);
        }
    }
}

void kit_table_draw(KitObject *self, KitCanvas *canvas)
{
    KitTable *t = (KitTable *)self;
    KitRect a = kit_table_body(t);
    KitRect saved = kit_clip_enter(canvas, self->area);

    kit_bevel(canvas, self->area, false);
    if (t->column_count) {
        draw_headings(t, canvas);
    }
    kit_clip_enter(canvas, a);
    kit_fill(canvas, a, KIT_ROLE_PANE);
    for (int32_t i = 0; i < kit_table_shown(t) + 1 && t->top + i < t->count && t->source; i++) {
        int32_t y = a.y + i * TABLE_ROW_H;
        if (y + TABLE_ROW_H > canvas->clip.y && y < canvas->clip.y + canvas->clip.h) {
            draw_row(t, canvas, t->top + i, y);
        }
    }
    if (kit_table_overflows(t)) {
        kit_draw(t->bar, canvas);
    }
    canvas->clip = saved;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
