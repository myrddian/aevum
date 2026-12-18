/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <kernel.h>

#include "term.h"

/* TermView: the console's cells drawn inside a margin of the body colour (the pane role), with no
 * bevel. Each poll reads the rows written since the last (ConRows) and marks them, so a step records
 * only those rows, each as runs of equal attribute (kit_text_styled), and the cursor as a block: its
 * cell with ink and paper swapped. A move of the ring's top redraws every row. Whatever the grid
 * does not cover, the margin and the remainder of a body that is not whole cells, is body colour. */

static KitRect text_area(const TermView *v)
{
    KitRect a = v->base.area;
    return (KitRect){a.x + TERM_MARGIN, a.y + TERM_MARGIN, v->cols * KIT_GLYPH_W, v->rows * KIT_GLYPH_H};
}

static int32_t clamp(int32_t value, int32_t least, int32_t most)
{
    return value < least ? least : value > most ? most : value;
}

void term_view_size(KitRect area, int32_t *cols, int32_t *rows)
{
    *cols = clamp((area.w - 2 * TERM_MARGIN) / KIT_GLYPH_W, 1, TERM_COLS_MAX);
    *rows = clamp((area.h - 2 * TERM_MARGIN) / KIT_GLYPH_H, 1, TERM_ROWS_MAX);
}

static void mark_rows(TermView *v, int32_t first, int32_t count)
{
    KitRect t = text_area(v);
    kit_window_damage(v->window, (KitRect){t.x, t.y + first * KIT_GLYPH_H, t.w, count * KIT_GLYPH_H});
}

void term_view_attach(TermView *view, KitWindow *kw, int32_t console, int32_t cols, int32_t rows)
{
    view->window = kw;
    view->console = console;
    view->cols = cols;
    view->rows = rows;
    view->all = true;
    view->cursor_x = -1;
    view->cursor_y = -1;
}

static void poll_cursor(TermView *v)
{
    int32_t x = -1;
    int32_t y = -1;

    ConCursor(v->console, &x, &y);
    if (x == v->cursor_x && y == v->cursor_y) {
        return;
    }
    if (v->cursor_y >= 0 && v->cursor_y < v->rows) {
        mark_rows(v, v->cursor_y, 1);
    }
    if (y >= 0 && y < v->rows) {
        mark_rows(v, y, 1);
    }
    v->cursor_x = x;
    v->cursor_y = y;
}

void term_view_poll(TermView *v)
{
    ConRowsInfo info;
    int32_t size = v->cols * v->rows * 2;
    int32_t got;

    if (v->console <= 0) {
        return;
    }
    info.since = v->since;
    info.all = v->all ? 1u : 0u;
    got = ConRows(v->console, v->cells, (uint32_t)size, &info);
    if (got != size) {
        v->all = true; /* the console was resized during the copy, or is gone: read it all again */
        return;
    }
    v->since = info.since;
    if (v->all || info.top != v->top) {
        v->top = info.top;
        v->all = false;
        mark_rows(v, 0, v->rows);
    } else {
        for (int32_t g = 0; g < v->rows; g++) {
            if (info.rows[g / 32] & (1u << (g % 32))) {
                mark_rows(v, (g - v->top + v->rows) % v->rows, 1);
            }
        }
    }
    poll_cursor(v);
}

/* The view's area outside the grid, in the body colour. */
static void draw_frame(TermView *v, KitCanvas *canvas)
{
    KitRect a = v->base.area;
    KitRect t = v->console > 0 ? text_area(v) : (KitRect){a.x + TERM_MARGIN, a.y + TERM_MARGIN, 0, 0};
    int32_t below = t.y + t.h;
    int32_t right = t.x + t.w;

    kit_fill(canvas, (KitRect){a.x, a.y, a.w, t.y - a.y}, KIT_ROLE_PANE);
    kit_fill(canvas, (KitRect){a.x, below, a.w, a.y + a.h - below}, KIT_ROLE_PANE);
    kit_fill(canvas, (KitRect){a.x, t.y, t.x - a.x, t.h}, KIT_ROLE_PANE);
    kit_fill(canvas, (KitRect){right, t.y, a.x + a.w - right, t.h}, KIT_ROLE_PANE);
}

/* Console row r: runs of equal attribute, the cursor's cell on its own with ink and paper swapped. */
static void draw_row(TermView *v, KitCanvas *canvas, int32_t r)
{
    KitRect t = text_area(v);
    const uint8_t *cells = v->cells + ((v->top + r) % v->rows) * v->cols * 2;
    int32_t y = t.y + r * KIT_GLYPH_H;
    int32_t cursor = r == v->cursor_y ? v->cursor_x : -1;
    char run[TERM_COLS_MAX];
    int32_t start = 0;

    while (start < v->cols) {
        uint8_t attr = cells[2 * start + 1];
        int32_t count = 0;
        if (start == cursor) {
            run[0] = (char)cells[2 * start];
            kit_text_styled(canvas, t.x + start * KIT_GLYPH_W, y, run, 1, v->ink.bg[attr], v->ink.fg[attr], v->smooth);
            start++;
            continue;
        }
        while (start + count < v->cols && start + count != cursor && cells[2 * (start + count) + 1] == attr) {
            run[count] = (char)cells[2 * (start + count)];
            count++;
        }
        kit_text_styled(canvas, t.x + start * KIT_GLYPH_W, y, run, count, v->ink.fg[attr], v->ink.bg[attr], v->smooth);
        start += count;
    }
}

static void view_draw(KitObject *self, KitCanvas *canvas)
{
    TermView *v = (TermView *)self;
    KitRect t = text_area(v);
    KitRect clip = canvas->clip;

    if (!v->inked || v->ink_stamp != canvas->theme->stamp) {
        term_ink_build(canvas->theme, &v->ink);
        v->inked = true;
        v->ink_stamp = canvas->theme->stamp;
    }
    draw_frame(v, canvas);
    if (v->console <= 0 || v->all) {
        return; /* cells holds no whole read of the console at its size: the next poll draws it all */
    }
    int32_t first = clamp((clip.y - t.y) / KIT_GLYPH_H, 0, v->rows);
    int32_t last = clamp((clip.y + clip.h - t.y + KIT_GLYPH_H - 1) / KIT_GLYPH_H, 0, v->rows);
    for (int32_t r = first; r < last; r++) {
        draw_row(v, canvas, r);
    }
}

/* A new size of the window: the console follows, and is read again whole at once, so the step that
 * placed the view draws it at its new size. A failed ConResize leaves the console at its size, drawn
 * in the corner of the area. */
static void view_place(KitObject *self, KitRect area)
{
    TermView *v = (TermView *)self;
    int32_t cols;
    int32_t rows;

    term_view_size(area, &cols, &rows);
    if (v->console <= 0 || (cols == v->cols && rows == v->rows)) {
        return;
    }
    if (ConResize(v->console, cols, rows) == 0) {
        v->cols = cols;
        v->rows = rows;
        v->cursor_y = -1;
    }
    v->all = true;
    term_view_poll(v); /* cells now has the old size's stride: read it again before this step draws */
}

/* Keys and characters go to the console; they change nothing in the window until the console's
 * program writes, which the next poll finds. */
static bool view_event(KitObject *self, const KitEvent *event)
{
    TermView *v = (TermView *)self;

    if (v->console <= 0 || !term_keys_event(&v->keys, v->console, event)) {
        return false;
    }
    kit_damage((KitRect){0, 0, 0, 0}); /* an empty mark: nothing changed, so no whole redraw */
    return true;
}

static void view_init(KitObject *self)
{
    TermView *v = (TermView *)self;
    v->smooth = true;
    v->cursor_x = -1;
    v->cursor_y = -1;
}

const KitClassTable term_view_class = {KIT_OBJECT_V1, TERM_VIEW_CLASS, sizeof(TermView), view_init, 0, 0,
                                       view_place, view_draw, view_event, 0, 0};

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
