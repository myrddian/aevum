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
 * (kit_text_styled), and the cursor as a block: its cell with ink and paper swapped, in Classic
 * so that it holds no smooth shade pair of its own. Whatever the
 * grid and the bar do not cover, the margin and the remainder of a body that is not whole cells or
 * is larger than the largest console, is body colour. The wheel and the bar move through history
 * (term_view_back); a key returns to live output. A drag over the text selects (select.c), drawn
 * with ink and paper swapped as the cursor is. The menus' commands arrive here too. Once the program
 * has ended, a StatusLine over the bottom of the view shows its exit code. */

#define TERM_WHEEL_LINES 3 /* a wheel notch, as LIBKIT's ScrollBar moves */
#define TERM_HID_MODIFIERS 224 /* HID 224 to 231: Ctrl, Shift, Alt and GUI, which leave history alone */
#define TERM_STATUS_H 20 /* LIBKIT's StatusLine */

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

/* The columns of a row drawn with ink and paper swapped: the cursor's, and the selected ones
 * [from, to), but not both. */
typedef struct {
    int32_t cursor, from, to;
} Swap;

static bool swapped(Swap s, int32_t c)
{
    return (c == s.cursor) != (c >= s.from && c < s.to);
}

/* Text row r: runs of equal attribute, each drawn swapped or not as a whole. */
static void draw_row(TermView *v, KitCanvas *canvas, int32_t r)
{
    KitRect t = term_view_text(v);
    const uint8_t *cells = row_cells(v, r);
    int32_t y = t.y + r * KIT_GLYPH_H;
    Swap sw = {v->back == 0 && r == v->cursor_y ? v->cursor_x : -1, 0, 0};
    char run[TERM_COLS_MAX];
    int32_t start = 0;

    term_select_span(v, r, &sw.from, &sw.to);
    while (start < v->cols) {
        uint8_t attr = cells[2 * start + 1];
        bool swap = swapped(sw, start);
        int32_t count = 0;
        while (start + count < v->cols && cells[2 * (start + count) + 1] == attr &&
               swapped(sw, start + count) == swap) {
            run[count] = (char)cells[2 * (start + count)];
            count++;
        }
        uint8_t ink = swap ? v->ink.bg[attr] : v->ink.fg[attr];
        uint8_t paper = swap ? v->ink.fg[attr] : v->ink.bg[attr];
        /* Swapped cells are drawn Classic, so the cursor and a selection take no smooth shade pair. */
        kit_text_styled(canvas, t.x + start * KIT_GLYPH_W, y, run, count, ink, paper, v->smooth && !swap);
        start += count;
    }
}

/* The text rows the clip meets. */
static void draw_rows(TermView *v, KitCanvas *canvas)
{
    KitRect t = term_view_text(v);
    KitRect clip = canvas->clip;
    int32_t first = clamp((clip.y - t.y) / KIT_GLYPH_H, 0, v->rows);
    int32_t last = clamp((clip.y + clip.h - t.y + KIT_GLYPH_H - 1) / KIT_GLYPH_H, 0, v->rows);
    if (!v->past_read) {
        first = first > v->back ? first : clamp(v->back, 0, last); /* history not read whole: left */
    }
    for (int32_t r = first; r < last; r++) {
        draw_row(v, canvas, r);
    }
}

static void view_draw(KitObject *self, KitCanvas *canvas)
{
    TermView *v = (TermView *)self;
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
    if (v->console > 0 && !v->all) {
        draw_rows(v, canvas); /* else cells holds no whole read at its size: the next poll draws it all */
    }
    if (v->done && meets(clip, v->status->area)) {
        kit_draw(v->status, canvas);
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
    kit_place(v->status, (KitRect){area.x, area.y + area.h - TERM_STATUS_H, area.w, TERM_STATUS_H});
    v->bar_range = -1; /* given again at the next poll, which draws the bar at its new size */
    term_view_size(area, &cols, &rows);
    if (v->console <= 0 || (cols == v->cols && rows == v->rows)) {
        return;
    }
    term_select_clear(v); /* its columns would name other cells */
    if (ConResize(v->console, cols, rows) == 0) {
        v->cols = cols;
        v->rows = rows;
        v->cursor_y = -1;
    }
    v->all = true;
    v->past_read = false;
    term_view_poll(v); /* cells now has the old size's stride: read it again before this step draws */
}

/* The pointer: a drag over the text selects, the wheel over the text moves through history, and the
 * bar takes the rest. */
static bool pointer_event(TermView *v, const KitEvent *e)
{
    if (term_select_pointer(v, e)) {
        return true;
    }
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

/* A key or character: to the console, where it returns the view to live output, or a shortcut. */
static bool key_event(TermView *v, const KitEvent *e)
{
    int32_t did = term_keys_event(&v->keys, v->console, e);

    v->pushed = v->pushed || did == TERM_KEY_PUSHED;
    if (did == TERM_KEY_PUSHED && returns(e)) {
        term_view_back(v, 0);
    } else if (did == TERM_KEY_COPY) {
        term_select_copy(v);
    } else if (did == TERM_KEY_PASTE) {
        term_view_back(v, 0);
        term_paste(v);
    }
    return did != TERM_KEY_OTHER;
}

/* A menu's command. */
static void command(TermView *v, uint32_t code)
{
    switch (code) {
    case TERM_CMD_CLOSE:
        v->closing = true;
        break;
    case TERM_CMD_COPY:
        term_select_copy(v);
        break;
    case TERM_CMD_PASTE:
        term_view_back(v, 0);
        term_paste(v);
        break;
    case TERM_CMD_SMOOTH:
    case TERM_CMD_CLASSIC:
        v->smooth = code == TERM_CMD_SMOOTH;
        term_view_mark(v, 0, v->rows);
        term_menu_send(v->window, v->smooth);
        kit_menu_enable(v->window, TERM_CMD_COPY, v->select.on);
        break;
    default:
        break;
    }
}

/* Keys and characters go to the console; they change nothing in the window until the console's
 * program writes, which the next poll finds, but for the return to live output. Every change an
 * event makes is marked with kit_window_damage and kit_window_scroll. */
static bool view_event(KitObject *self, const KitEvent *event)
{
    TermView *v = (TermView *)self;
    bool used = true;

    if (v->console <= 0) {
        return false;
    }
    v->input = v->input || event->kind != KIT_EV_TIMER;
    if (event->kind == KIT_EV_WHEEL || event->kind == KIT_EV_BUTTON || event->kind == KIT_EV_MOTION) {
        used = pointer_event(v, event);
    } else if (event->kind == KIT_EV_MENU) {
        command(v, event->code);
    } else {
        if (event->kind == KIT_EV_FOCUS && !event->pressed) {
            v->select.dragging = false; /* the release goes elsewhere */
        }
        used = key_event(v, event);
    }
    if (used) {
        kit_window_scoped(v->window);
    }
    return used;
}

void term_view_done(TermView *v, int32_t code)
{
    char text[24] = "done "; /* "done -2147483648" and its NUL fit */
    char digits[12];
    uint32_t n = code < 0 ? 0u - (uint32_t)code : (uint32_t)code;
    int32_t at = 5;
    int32_t count = 0;

    do {
        digits[count++] = (char)('0' + n % 10);
        n /= 10;
    } while (n != 0);
    if (code < 0) {
        text[at++] = '-';
    }
    while (count > 0) {
        text[at++] = digits[--count];
    }
    text[at] = 0;
    kit_status_text(v->status, text);
    v->done = true;
    kit_window_damage(v->window, v->status->area);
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
    v->status = kit_create("StatusLine", 0, 0, 0);
}

static void view_destroy(KitObject *self)
{
    kit_destroy(((TermView *)self)->bar);
    kit_destroy(((TermView *)self)->status);
}

const KitClassTable term_view_class = {KIT_OBJECT_V1, TERM_VIEW_CLASS, sizeof(TermView), view_init, view_destroy, 0,
                                       view_place, view_draw, view_event, 0, 0};

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
