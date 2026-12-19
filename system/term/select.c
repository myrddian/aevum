/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <cons32_gui.h>
#include <kernel.h>
#include <string.h>

#include "term.h"

/* TermView's selection, copy and paste. A drag over the text selects whole cells, from the cell
 * pressed to the cell the pointer is over, across history and live rows, in reading order. The
 * selection is kept as lines of the content (TermCell), so it stays with its text while output
 * scrolls it, into history too, and is shown with ink and paper swapped wherever its lines are
 * shown. A line that leaves history leaves the selection. A console with no history cannot follow
 * its text: output that scrolls it clears the selection (history.c). A resize clears it.
 *
 * Copy puts the selected cells on the clipboard as GUI_CLIP_TEXT: each line's cells, trailing blanks
 * left out, the lines joined by \n; a NUL cell is a blank. Paste reads the clipboard's text and
 * pushes each byte to the console as a character (type 7), as the queue takes them: the rest waits
 * for the next turn, so a paste longer than the queue's 256 events is not cut. */

#define BUTTON_LEFT 1u
#define READ_TRIES 4
#define WORD_CHAR 0x07000000u

/* The most text a copy makes: every history and live row, each with its \n. */
static char text[(CON_HISTORY_ROWS + TERM_ROWS_MAX) * (TERM_COLS_MAX + 1)];

static int32_t clamp(int32_t value, int32_t least, int32_t most)
{
    return value < least ? least : value > most ? most : value;
}

/* The line shown on text row r: history rows above back, live rows below. */
static uint32_t line_of(const TermView *v, int32_t r)
{
    return v->serial - (uint32_t)v->back + (uint32_t)r;
}

/* The text row that shows line, which may be off the view (negative, or rows or more). */
static int32_t row_of(const TermView *v, uint32_t line)
{
    return (int32_t)(line - line_of(v, 0));
}

/* Whether a comes before b in reading order. Lines compare as distances from the view's first. */
static bool before(const TermView *v, TermCell a, TermCell b)
{
    int32_t ra = row_of(v, a.line);
    int32_t rb = row_of(v, b.line);
    return ra < rb || (ra == rb && a.col < b.col);
}

/* The selection's first and last cells in reading order. */
static void ends(const TermView *v, TermCell *first, TermCell *last)
{
    bool forward = !before(v, v->select.to, v->select.from);
    *first = forward ? v->select.from : v->select.to;
    *last = forward ? v->select.to : v->select.from;
}

/* Marks the selection's rows that show. */
static void mark(TermView *v)
{
    TermCell first;
    TermCell last;

    if (v->select.on) {
        ends(v, &first, &last);
        term_view_mark(v, row_of(v, first.line), row_of(v, last.line) - row_of(v, first.line) + 1);
    }
}

bool term_select_has(const TermView *v, int32_t r, int32_t c)
{
    TermCell first;
    TermCell last;
    TermCell at = {line_of(v, r), c};

    if (!v->select.on) {
        return false;
    }
    ends(v, &first, &last);
    return !before(v, at, first) && !before(v, last, at);
}

void term_select_clear(TermView *v)
{
    mark(v);
    v->select.on = false;
    v->select.dragging = false;
    kit_menu_enable(v->window, TERM_CMD_COPY, false);
}

/* The cell under the pointer, held to the text. */
static TermCell cell_at(const TermView *v, int32_t x, int32_t y)
{
    KitRect t = term_view_text(v);
    int32_t r = clamp((y - t.y) / KIT_GLYPH_H, 0, v->rows - 1);
    TermCell cell = {line_of(v, r), clamp((x - t.x) / KIT_GLYPH_W, 0, v->cols - 1)};
    return cell;
}

bool term_select_pointer(TermView *v, const KitEvent *e)
{
    KitRect t = term_view_text(v);
    TermCell cell;

    if (e->kind == KIT_EV_BUTTON && e->code == BUTTON_LEFT && e->pressed) {
        if (e->x < t.x || e->y < t.y || e->x >= t.x + t.w || e->y >= t.y + t.h) {
            return false;
        }
        term_select_clear(v);
        v->select.dragging = true;
        v->select.from = cell_at(v, e->x, e->y);
        v->select.to = v->select.from;
        return true;
    }
    if (!v->select.dragging || (e->kind != KIT_EV_MOTION && e->kind != KIT_EV_BUTTON)) {
        return false;
    }
    cell = cell_at(v, e->x, e->y);
    if (cell.line != v->select.to.line || cell.col != v->select.to.col) {
        mark(v);
        v->select.to = cell;
        v->select.on = cell.line != v->select.from.line || cell.col != v->select.from.col;
        mark(v);
        kit_menu_enable(v->window, TERM_CMD_COPY, v->select.on);
    }
    v->select.dragging = e->kind == KIT_EV_MOTION;
    return true;
}

/* The cells of line, as kept: a history row at serial, a live row from the last read; null for a
 * line history no longer keeps, or one past the live rows. */
static const uint8_t *cells_of(const TermView *v, uint32_t line)
{
    int32_t live = (int32_t)(line - v->serial);

    if (live >= 0) {
        return live < v->rows ? v->cells + ((v->top + live) % v->rows) * v->cols * 2 : NULL;
    }
    if (!v->history || -live > v->count) {
        return NULL;
    }
    return v->history->rows[line % CON_HISTORY_ROWS];
}

/* Appends columns from to last of one line, trailing blanks left out. */
static int32_t copy_line(const uint8_t *cells, int32_t from, int32_t last, int32_t used)
{
    int32_t end = used;

    for (int32_t c = from; cells && c <= last; c++) {
        uint8_t ch = cells[2 * c];
        text[used++] = (char)(ch ? ch : ' ');
        end = ch && ch != ' ' ? used : end;
    }
    return end;
}

/* The selection's text in text; returns its length. */
static int32_t gather(const TermView *v)
{
    TermCell first;
    TermCell last;
    int32_t used = 0;

    ends(v, &first, &last);
    for (uint32_t line = first.line;; line++) {
        int32_t from = line == first.line ? first.col : 0;
        int32_t to = line == last.line ? last.col : v->cols - 1;
        used = copy_line(cells_of(v, line), from, to, used);
        if (line == last.line) {
            return used;
        }
        text[used++] = '\n';
    }
}

void term_select_copy(TermView *v)
{
    GuiClipPart part;
    int32_t size = 0;

    if (!v->select.on) {
        return;
    }
    /* The history rows are read as kept at one serial: output that moved it meanwhile may have
     * overwritten them, so they are read again. */
    for (int32_t tries = 0; tries < READ_TRIES; tries++) {
        term_view_poll(v);
        size = gather(v);
        if (!v->history || v->history->serial == v->serial) {
            break;
        }
    }
    if (size > 0) {
        part.type = GUI_CLIP_TEXT;
        part.size = (uint32_t)size;
        part.data = text;
        gui_clip_copy(&part, 1);
    }
}

void term_paste(TermView *v)
{
    int32_t size = gui_clip_read(GUI_CLIP_TEXT, NULL, 0);

    if (size <= 0 || size > TERM_PASTE_MAX) {
        return;
    }
    size = gui_clip_read(GUI_CLIP_TEXT, v->paste.bytes, TERM_PASTE_MAX);
    v->paste.at = 0;
    v->paste.size = size > 0 ? (uint32_t)size : 0;
    term_paste_feed(v);
}

void term_paste_feed(TermView *v)
{
    while (v->paste.at < v->paste.size) {
        int32_t pushed = ConPush(v->console, WORD_CHAR | v->paste.bytes[v->paste.at]);
        if (pushed == KERR_NO_SPACE && !v->done) {
            return; /* the rest goes next turn */
        }
        v->paste.at = pushed == 0 ? v->paste.at + 1 : v->paste.size;
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
