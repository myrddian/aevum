/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <kernel.h>
#include <string.h>

#include "term.h"

/* TermView's reads: the live rows (ConRows), the history above them (ConScrollback) and the cursor,
 * once a step, whatever arrived since the last read. A row that only moved is not drawn again: its
 * pixels move (kit_window_scroll), so a line of output that scrolls the console costs one scroll
 * and one row of text.
 *
 * Live, the view shows the console's rows; when the ring's top moved by k, the text moved up k rows.
 * In history it shows back rows of history above them, and output that scrolls the console out
 * adds to back, so the first shown line stays, until back reaches the rows kept: then the view
 * stays at the oldest, and the text moves up. History is read as kept at one serial with the live
 * rows; a serial that moved during the read means the kernel overwrote rows, so all are read again
 * (spec/abi/kernel-v12.md). */

#define TERM_READ_TRIES 4

/* The live cells as last marked, so a row that changed in place marks only its cells that changed: a
 * key's echo then draws a cell or two, not a row of 80. TERM shows one view. */
static uint16_t shown[TERM_COLS_MAX * TERM_ROWS_MAX];

/* Marks cells first to last - 1 of view row r, those that exist. */
static void mark_cells(TermView *v, int32_t r, int32_t first, int32_t last)
{
    KitRect t = term_view_text(v);

    if (r >= 0 && r < v->rows && first >= 0 && first < last && last <= v->cols) {
        kit_window_damage(v->window, (KitRect){t.x + first * KIT_GLYPH_W, t.y + r * KIT_GLYPH_H,
                                               (last - first) * KIT_GLYPH_W, KIT_GLYPH_H});
    }
}

/* Marks the cells of grid row g, shown live at view row r, that differ from shown, and keeps them. */
static void mark_changed(TermView *v, int32_t g, int32_t r)
{
    const uint8_t *now = v->cells + g * v->cols * 2;
    uint16_t *was = shown + g * v->cols;
    int32_t first = 0;
    int32_t last = v->cols;

    while (first < last && (now[2 * first] | now[2 * first + 1] << 8) == was[first]) {
        first++;
    }
    while (last > first && (now[2 * last - 2] | now[2 * last - 1] << 8) == was[last - 1]) {
        last--;
    }
    for (int32_t c = first; c < last; c++) {
        was[c] = (uint16_t)(now[2 * c] | now[2 * c + 1] << 8);
    }
    mark_cells(v, r, first, last);
}

static int32_t clamp(int32_t value, int32_t least, int32_t most)
{
    return value < least ? least : value > most ? most : value;
}

/* Copies the live rows written since the last read, or all. False when the console's size changed
 * during the copy, or it is gone: the next poll reads it all again. */
static bool read_live(TermView *v, ConRowsInfo *info)
{
    int32_t size = v->cols * v->rows * 2;

    info->since = v->since;
    info->all = v->all ? 1u : 0u;
    if (ConRows(v->console, v->cells, (uint32_t)size, info) != size) {
        v->all = true;
        return false;
    }
    v->since = info->since;
    return true;
}

/* Brings back to history's serial s: the rows scrolled out since the last read are added, up to the
 * rows kept. Returns how many rows the shown text moved up, at most the view's rows. */
static int32_t follow(TermView *v, uint32_t s, int32_t top)
{
    uint32_t out = s - v->serial;
    int32_t was = v->back;
    uint32_t moved;

    if (v->history) {
        v->count = (int32_t)v->history->count;
        v->serial = s;
    }
    if (out != 0) {
        v->past_read = false;
    }
    if (was == 0 && !v->history) {
        return (top - v->top + v->rows) % v->rows; /* a move of rows or more looks like less, but every
                                                     * row it changed is in ConRows' bits */
    }
    if (was == 0) {
        return out >= (uint32_t)v->rows ? v->rows : (int32_t)out; /* exact: rows or more redraw all */
    }
    v->back = out >= (uint32_t)v->count ? v->count : clamp(was + (int32_t)out, 0, v->count);
    moved = out - (uint32_t)(v->back - was); /* the rows past the oldest kept */
    return moved >= (uint32_t)v->rows ? v->rows : (int32_t)moved;
}

/* Moves the text that moved up and marks the rows that changed, where they show. */
static void show_live(TermView *v, const ConRowsInfo *info, uint32_t s)
{
    bool live = v->back == 0;
    int32_t moved = follow(v, s, info->top);

    v->top = info->top;
    if (v->all || moved > 0 || !live) {
        for (int32_t c = 0; c < v->cols * v->rows; c++) { /* every changed row is marked whole */
            shown[c] = (uint16_t)(v->cells[2 * c] | v->cells[2 * c + 1] << 8);
        }
    }
    if (v->all || moved >= v->rows) {
        v->all = false;
        term_view_mark(v, 0, v->rows);
        return;
    }
    if (moved > 0 && !v->history) {
        term_select_clear(v); /* its lines are named by history's serial, which this console lacks */
    }
    if (moved > 0) {
        kit_window_scroll(v->window, term_view_text(v), -moved * KIT_GLYPH_H);
        v->cursor_y -= live ? moved : 0; /* the cursor's cell moved with the text */
    }
    for (int32_t g = 0; g < v->rows; g++) {
        if ((info->rows[g / 32] & (1u << (g % 32))) && live && moved == 0) {
            mark_changed(v, g, (g - v->top + v->rows) % v->rows);
        } else if (info->rows[g / 32] & (1u << (g % 32))) {
            term_view_mark(v, (g - v->top + v->rows) % v->rows + v->back, 1);
        }
    }
}

/* Copies the history rows shown, as kept at v->serial. False when output overtook the copy. */
static bool read_past(TermView *v)
{
    int32_t shown = v->back < v->rows ? v->back : v->rows;

    for (int32_t r = 0; r < shown; r++) {
        uint32_t slot = (v->serial - (uint32_t)(v->back - r)) % CON_HISTORY_ROWS;
        memcpy(v->past[r], v->history->rows[slot], (size_t)(v->cols * 2));
    }
    return v->history->serial == v->serial;
}

/* The cursor is shown live only; in history it is followed and drawn when the view returns. */
static void poll_cursor(TermView *v)
{
    int32_t x = -1;
    int32_t y = -1;

    ConCursor(v->console, &x, &y);
    if (x == v->cursor_x && y == v->cursor_y) {
        return;
    }
    if (v->back == 0) {
        mark_cells(v, v->cursor_y, v->cursor_x, v->cursor_x + 1);
        mark_cells(v, y, x, x + 1);
    }
    v->cursor_x = x;
    v->cursor_y = y;
}

/* The bar spans history and the live rows, and shows the first shown line. */
static void sync_bar(TermView *v)
{
    int32_t range = (v->count + v->rows) << 16 | v->rows;
    int32_t value = v->count - v->back;
    KitValue k = {KIT_VALUE_INT, range, 0, 0};

    if (range == v->bar_range && value == v->bar_value) {
        return;
    }
    kit_set(v->bar, KIT_PROP_RANGE, &k);
    k.number = value;
    kit_set(v->bar, KIT_PROP_VALUE, &k);
    v->bar_range = range;
    v->bar_value = value;
    kit_window_damage(v->window, v->bar->area);
}

/* Whether nothing has changed since the last read: no row, cursor move or history row, and no read
 * pending. Then a poll costs one kernel call, which matters when TERM idles under a full-screen
 * program, whose frame rate TERM's polling would otherwise share. */
static bool unchanged(const TermView *v)
{
    return !v->all && (v->back == 0 || v->past_read) && ConChanged(v->console) == v->since &&
           (!v->history || v->history->serial == v->serial);
}

void term_view_poll(TermView *v)
{
    ConRowsInfo info;

    if (v->console <= 0) {
        return;
    }
    if (unchanged(v)) {
        sync_bar(v);
        return;
    }
    for (int32_t tries = 0; tries < TERM_READ_TRIES; tries++) {
        uint32_t s = v->history ? v->history->serial : 0;
        if (!read_live(v, &info)) {
            break;
        }
        show_live(v, &info, s);
        if (v->back == 0 || v->past_read) {
            break;
        }
        v->past_read = read_past(v);
        if (v->past_read) {
            break;
        }
    }
    if (v->back > 0 && !v->past_read) {
        /* Output overtook every try: back and serial are older than cells and top, so no row is
         * drawn this step, and the next read copies and marks every row. */
        v->all = true;
    }
    poll_cursor(v);
    sync_bar(v);
}

void term_view_back(TermView *v, int32_t back)
{
    back = clamp(back, 0, v->count);
    if (v->console <= 0 || back == v->back) {
        return;
    }
    if (v->back == 0) {
        term_view_mark(v, v->cursor_y, 1); /* drawn again without the cursor where it moves to */
    }
    kit_window_scroll(v->window, term_view_text(v), (back - v->back) * KIT_GLYPH_H);
    v->back = back;
    v->past_read = false;
    if (back == 0) {
        term_view_mark(v, v->cursor_y, 1);
    }
    term_view_poll(v);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
