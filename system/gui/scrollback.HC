/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The viewport is an offset above the live grid. While reading older
// output, keep the same first line until it actually leaves the ring.
static U0 ScrollSync(class Pane *p)
{
    U32 serial = p->history->serial;
    U32 delta = serial - p->scroll_serial;
    if (p->scroll && delta) {
        U32 available = p->history->count;
        if (delta > available - p->scroll) {
            p->scroll = available;
            p->inks = 0;
        } else {
            p->scroll += delta;
        }
    }
    p->scroll_serial = serial;
}

static U0 ScrollTo(class Pane *p, I32 offset)
{
    I32 limit = p->history->count;
    offset = offset < 0 ? 0 : (offset > limit ? limit : offset);
    if (offset != p->scroll) {
        p->scroll = offset;
        // The viewport and live ring use different row order.
        p->inks = 0;
    }
}

static U0 ScrollView(class Pane *p, U32 changed, Bool force)
{
    p->changed = changed;
    if (p->inks != pane_inks) {
        I32 bytes = p->columns * 2;
        I32 past = p->scroll < p->rows ? p->scroll : p->rows;
        I32 size = p->rows * bytes;
        if (past < p->rows && ConCells(p->console, p->cells + past * bytes, size - past * bytes) != size) {
            return;
        }
        for (I32 i = 0; i < past; i++) {
            U32 index = (p->scroll_serial - p->scroll + i) % CON_HISTORY_ROWS;
            memcpy(p->cells + i * bytes, p->history->rows[index], bytes);
        }
        if (p->history->serial != p->scroll_serial) {
            // A writer rotated the live grid during the read. Retry next turn.
            p->inks = 0;
            return;
        }
        pane_read.top = 0;
        PaneRows(p, true, true);
        PaneCursor(p, -1, -1);
        p->inks = pane_inks;
    } else if (force) {
        ReplayRows(p);
    }
}

// Floating compact consoles have an eight-pixel gutter. Preserve every
// client cell on glyph-plane and tiled consoles by using a title slider.
class ScrollBar {
    I32 x, y, length, start, size;
};

static Bool ScrollGeometry(class Pane *p, class ScrollBar *b)
{
    if (!p->history || !p->cells || !p->rows) {
        return false;
    }
    I32 count = p->history->count;
    b->x = (p->x + p->w) / 8 - 1;
    b->y = p->y / 16;
    b->length = p->rows;
    if (p->inset) {
        b->y++;
    } else {
        I32 space = p->columns - (p->node < 0 ? 24 : 14);
        if (!count || p->columns < 48 || strlen(p->title) + (p->done ? 18 : 1) >= space) {
            return false;
        }
        b->length = 10;
        b->x -= p->node < 0 ? 22 : 12;
    }
    I32 track = b->length - 2;
    b->size = track * p->rows / (count + p->rows);
    if (b->size < 1) {
        b->size = 1;
    }
    I32 travel = track - b->size;
    b->start = 1 + (count ? ((count - p->scroll) * travel + count / 2) / count : 0);
    return true;
}

static U0 ScrollDraw(class Pane *p, class Theme *t, Bool force)
{
    class ScrollBar b;
    if (!ScrollGeometry(p, &b) || (!force && p->thumb == b.start && p->thumb_size == b.size)) {
        return;
    }
    p->thumb = b.start;
    p->thumb_size = b.size;
    U32 ink = t->title_text;
    U32 face = t->title;
#ifdef GUI_V2
    if (Workstation(t)) {
        ink = 65;
        face = 75;
    }
#endif
    U32 track[PANE_ROWS_MAX];
    track[0] = ScreenCell(p->inset ? '^' : '<', ink, face, 0);
    for (I32 i = 1; i < b.length - 1; i++) {
        Bool thumb = i >= b.start && i < b.start + b.size;
        U32 grip = p->inset ? '=' : '|';
        if (i != b.start + b.size / 2) {
            grip = ' ';
        }
        track[i] = thumb ? ScreenCell(grip, face, ink, 0) : ScreenCell(176, ink, face, 0);
    }
    track[b.length - 1] = ScreenCell(p->inset ? 'v' : '>', ink, face, 0);
    I32 width = p->inset ? 1 : b.length;
    ScreenRows(b.x, b.y, track, width, width, p->inset ? b.length : 1);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
