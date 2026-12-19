/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <kernel.h>

#include "term.h"

/* TermView: the console's cells drawn inside a margin of the body colour (the pane role), with no
 * bevel, and a scroll bar at the right edge inside the margin. Each poll reads what changed since the
 * last (history.c) and marks it, so a step records only those rows, each as runs of equal attribute
 * (kit_text_styled), and the cursor as a block: its cell with ink and paper swapped. Whatever the
 * grid and the bar do not cover, the margin and the remainder of a body that is not whole cells or
 * is larger than the largest console, is body colour. The wheel and the bar move through history
 * (term_view_back); a key returns to live output. */

#define TERM_WHEEL_LINES 3 /* a wheel notch, as LIBKIT's ScrollBar moves */
#define TERM_HID_MODIFIERS 224 /* HID 224 to 231: Ctrl, Shift, Alt and GUI, which leave history alone */

KitRect term_view_text(const TermView *v)
{
    KitRect a = v->base.area;
    return (KitRect){a.x + TERM_MARGIN, a.y + TERM_MARGIN, v->cols * KIT_GLYPH_W, v->rows * KIT_GLYPH_H};
}

static KitRect bar_area(KitRect a)
{
    int32_t h = a.h - 2 * TERM_MARGIN;
    return (KitRect){a.x + a.w - TERM_MARGIN - TERM_BAR, a.y + TERM_MARGIN, TERM_BAR, h > 0 ? h : 0};
}

static bool inside(KitRect r, int32_t x, int32_t y)
{
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

static bool meets(KitRect a, KitRect b)
{
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

static int32_t clamp(int32_t value, int32_t least, int32_t most)
{
    return value < least ? least : value > most ? most : value;
}

void term_view_size(KitRect area, int32_t *cols, int32_t *rows)
{
    *cols = clamp((area.w - 2 * TERM_MARGIN - TERM_BAR) / KIT_GLYPH_W, 1, TERM_COLS_MAX);
    *rows = clamp((area.h - 2 * TERM_MARGIN) / KIT_GLYPH_H, 1, TERM_ROWS_MAX);
}

void term_view_mark(TermView *v, int32_t first, int32_t count)
{
    KitRect t = term_view_text(v);
    int32_t last = clamp(first + count, 0, v->rows);

    first = clamp(first, 0, v->rows);
    if (first < last) {
        kit_window_damage(v->window, (KitRect){t.x, t.y + first * KIT_GLYPH_H, t.w, (last - first) * KIT_GLYPH_H});
    }
}

void term_view_attach(TermView *view, KitWindow *kw, int32_t console, int32_t cols, int32_t rows,
                      const ConHistory *history)
{
    view->window = kw;
    view->console = console;
    view->cols = cols;
    view->rows = rows;
    view->all = true;
    view->history = history;
    view->serial = history ? history->serial : 0;
    view->cursor_x = -1;
    view->cursor_y = -1;
}

/* The view's area outside the grid, in the body colour. */
static void draw_frame(TermView *v, KitCanvas *canvas)
{
    KitRect a = v->base.area;
    KitRect t = v->console > 0 ? term_view_text(v) : (KitRect){a.x + TERM_MARGIN, a.y + TERM_MARGIN, 0, 0};
    int32_t below = t.y + t.h;
    int32_t right = t.x + t.w;

    kit_fill(canvas, (KitRect){a.x, a.y, a.w, t.y - a.y}, KIT_ROLE_PANE);
    kit_fill(canvas, (KitRect){a.x, below, a.w, a.y + a.h - below}, KIT_ROLE_PANE);
    kit_fill(canvas, (KitRect){a.x, t.y, t.x - a.x, t.h}, KIT_ROLE_PANE);
    kit_fill(canvas, (KitRect){right, t.y, a.x + a.w - right, t.h}, KIT_ROLE_PANE);
}

/* Text row r: a history row above back, a console row below. */
static const uint8_t *row_cells(const TermView *v, int32_t r)
{
    return r < v->back ? v->past[r] : v->cells + ((v->top + r - v->back) % v->rows) * v->cols * 2;
}

/* Text row r: runs of equal attribute, the cursor's cell on its own with ink and paper swapped. */
static void draw_row(TermView *v, KitCanvas *canvas, int32_t r)
{
    KitRect t = term_view_text(v);
    const uint8_t *cells = row_cells(v, r);
    int32_t y = t.y + r * KIT_GLYPH_H;
    int32_t cursor = v->back == 0 && r == v->cursor_y ? v->cursor_x : -1;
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
    KitRect t = term_view_text(v);
    KitRect clip = canvas->clip;

    if (!v->inked || v->ink_stamp != canvas->theme->stamp) {
        term_ink_build(canvas->theme, &v->ink);
        v->inked = true;
        v->ink_stamp = canvas->theme->stamp;
    }
    draw_frame(v, canvas);
    if (meets(clip, v->bar->area)) {
        kit_draw(v->bar, canvas);
    }
    if (v->console <= 0 || v->all) {
        return; /* cells holds no whole read of the console at its size: the next poll draws it all */
    }
    int32_t first = clamp((clip.y - t.y) / KIT_GLYPH_H, 0, v->rows);
    int32_t last = clamp((clip.y + clip.h - t.y + KIT_GLYPH_H - 1) / KIT_GLYPH_H, 0, v->rows);
    if (!v->past_read) {
        first = first > v->back ? first : clamp(v->back, 0, last); /* history not read whole: left */
    }
    for (int32_t r = first; r < last; r++) {
        draw_row(v, canvas, r);
    }
}

/* A new size of the window: the bar moves to its right edge and the console follows, clamped to
 * 128 x 64, and is read again whole at once, so the step that placed the view draws it at its new
 * size, history too. A failed ConResize leaves the console at its size, drawn in the corner. */
static void view_place(KitObject *self, KitRect area)
{
    TermView *v = (TermView *)self;
    int32_t cols;
    int32_t rows;

    kit_place(v->bar, bar_area(area));
    v->bar_range = -1; /* given again at the next poll, which draws the bar at its new size */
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
    v->past_read = false;
    term_view_poll(v); /* cells now has the old size's stride: read it again before this step draws */
}

/* The pointer: the wheel over the text moves through history, and the bar takes the rest. */
static bool pointer_event(TermView *v, const KitEvent *e)
{
    if (e->kind == KIT_EV_WHEEL && !inside(v->bar->area, e->x, e->y)) {
        if (!inside(v->base.area, e->x, e->y)) {
            return false;
        }
        term_view_back(v, v->back + (int32_t)e->code * TERM_WHEEL_LINES);
        return true;
    }
    return kit_event(v->bar, e);
}

/* A key pressed or a character returns to live output, but for the modifiers alone. */
static bool returns(const KitEvent *e)
{
    return e->kind == KIT_EV_CHAR || (e->kind == KIT_EV_KEY && e->pressed && e->code < TERM_HID_MODIFIERS);
}

/* Keys and characters go to the console; they change nothing in the window until the console's
 * program writes, which the next poll finds, but for the return to live output. Every change an
 * event makes is marked with kit_window_damage and kit_window_scroll. */
static bool view_event(KitObject *self, const KitEvent *event)
{
    TermView *v = (TermView *)self;
    bool used;

    if (v->console <= 0) {
        return false;
    }
    if (event->kind == KIT_EV_WHEEL || event->kind == KIT_EV_BUTTON || event->kind == KIT_EV_MOTION) {
        used = pointer_event(v, event);
    } else {
        if (returns(event)) {
            term_view_back(v, 0);
        }
        used = term_keys_event(&v->keys, v->console, event);
    }
    if (used) {
        kit_window_scoped(v->window);
    }
    return used;
}

/* The bar's pointer moved the first shown line. */
static void bar_changed(KitObject *bar, uint32_t what, int32_t command, void *owner)
{
    TermView *v = (TermView *)owner;
    KitValue value;

    (void)command;
    if (what == KIT_CHANGED && kit_get(bar, KIT_PROP_VALUE, &value) == 0) {
        term_view_back(v, v->count - value.number);
    }
}

static void view_init(KitObject *self)
{
    TermView *v = (TermView *)self;
    v->smooth = true;
    v->cursor_x = -1;
    v->cursor_y = -1;
    v->bar_range = -1;
    v->bar = kit_create("ScrollBar", bar_changed, v, 0);
}

static void view_destroy(KitObject *self)
{
    kit_destroy(((TermView *)self)->bar);
}

const KitClassTable term_view_class = {KIT_OBJECT_V1, TERM_VIEW_CLASS, sizeof(TermView), view_init, view_destroy, 0,
                                       view_place, view_draw, view_event, 0, 0};

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
