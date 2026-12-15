/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

static I32 PaneAt(class GuiState *g, I32 x, I32 y);
static I32 thumb_grab;
static Bool scroll_pressed;
static Bool shift_left, shift_right;
static U32 scroll_keys;

// Only intercept Shift+PageUp/PageDown/Home/End. Remember the press
// so that releasing Shift first cannot leak a stray key-up to the client.
static Bool ScrollKey(class GuiState *g, U32 key, Bool pressed)
{
    if (key == 225) {
        shift_left = pressed;
    } else if (key == 229) {
        shift_right = pressed;
    }
    if (key < 74 || key > 78 || key == 76) {
        return false;
    }
    U32 mask = 1u << (key - 74);
    if (!pressed) {
        Bool taken = (scroll_keys & mask) != 0;
        scroll_keys &= ~mask;
        return taken;
    }
    if ((!shift_left && !shift_right) || g->cmdline_focus || g->focus < 0) {
        return false;
    }
    class Pane *p = &g->panes[g->focus];
    if (!p->used || !p->history) {
        return false;
    }
    ScrollSync(p);
    I32 page = p->rows > 1 ? p->rows - 1 : 1;
    if (key == 74 || key == 77) {
        ScrollTo(p, key == 74 ? CON_HISTORY_ROWS : 0);
    } else {
        ScrollTo(p, p->scroll + (key == 75 ? page : -page));
    }
    scroll_keys |= mask;
    return true;
}

static I32 ScrollCoord(class GuiState *g, class Pane *p, class ScrollBar *b)
{
    return p->inset ? g->pointer_y - b->y * 16 : g->pointer_x - b->x * 8;
}

static U0 ScrollMotion(class GuiState *g, class Pane *p)
{
    class ScrollBar b;
    ScrollSync(p);
    if (!ScrollGeometry(p, &b)) {
        return;
    }
    I32 cell = p->inset ? 16 : 8;
    I32 span = (b.length - 2 - b.size) * cell;
    I32 pos = ScrollCoord(g, p, &b) - thumb_grab - cell;
    if (span > 0) {
        pos = pos < 0 ? 0 : (pos > span ? span : pos);
        ScrollTo(p, ((span - pos) * p->history->count + span / 2) / span);
    }
}

static Bool ScrollPress(class GuiState *g, I32 slot, class Pane *p)
{
    class ScrollBar b;
    if (!ScrollGeometry(p, &b)) {
        return false;
    }
    I32 cell = p->inset ? 16 : 8;
    I32 pos = ScrollCoord(g, p, &b);
    if (pos < 0 || pos >= b.length * cell ||
        (p->inset ? g->pointer_x / 8 != b.x : g->pointer_y / 16 != b.y)) {
        return false;
    }
    if (g->focus != slot) {
        FocusSet(g, slot);
    }
    if (g->cmdline_focus) {
        CmdlineFocus(g, false);
    }
    scroll_pressed = true;
    I32 at = pos / cell;
    if (at >= b.start && at < b.start + b.size) {
        scroll_drag = p;
        thumb_grab = pos - b.start * cell;
    } else {
        I32 step = at == 0 || at == b.length - 1 ? 1 : p->rows - 1;
        ScrollTo(p, p->scroll + (at < b.start ? step : -step));
    }
    return true;
}

static Bool ScrollPointer(class GuiState *g, U32 event)
{
    U32 button = event & 255;
    if (event >> 24 == ROUTE_MOTION) {
        if (!scroll_drag) {
            return false;
        }
        g->pointer_x = event & 1023;
        g->pointer_y = (event >> 10) & 1023;
        ScrollMotion(g, scroll_drag);
        return true;
    }
    if (scroll_pressed && button == ROUTE_LEFT && !(event & ROUTE_PRESSED)) {
        scroll_pressed = false;
        scroll_drag = NULL;
        return true;
    }
    if (capture_port || g->drag >= 0 || !(event & ROUTE_PRESSED)) {
        return false;
    }
    I32 slot = PaneAt(g, g->pointer_x, g->pointer_y);
    if (slot < 0 || !g->panes[slot].used || !g->panes[slot].history) {
        return false;
    }
    class Pane *p = &g->panes[slot];
    ScrollSync(p);
    if (button == 6 || button == 7) {
        ScrollTo(p, p->scroll + (button == 6 ? 3 : -3));
        return true;
    }
    return button == ROUTE_LEFT && ScrollPress(g, slot, p);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
