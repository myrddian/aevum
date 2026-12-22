/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// A console-window TERM between its start and its window (term_open.HC). TERM opens its window a
// moment after the desktop starts it, so:
// - on DESKTOP (ruling R15) its window takes the focus and comes to the front only if the focus
//   has not moved to another window since; otherwise it opens unfocused, just below the focused
//   window. A DESKTOP shell TERM that ends with no window is replaced by a text pane SHELL once
//   DESKTOP shows (ruling R17).
// - in a tiled frame (ruling R17), a tile kept for a frame's shell TERM that closes unclaimed (TERM
//   ended, or the 5 s are up) becomes a text pane SHELL in place, so no frame is left without one.

#define TERM_WAITS GUI_PANES_MAX // DESKTOP TERMs whose windows may be awaited at once

static I32 term_wait_task[TERM_WAITS];   // a DESKTOP TERM whose window has not come, or 0
static Bool term_wait_moved[TERM_WAITS]; // the focus moved to another window since it started
static Bool term_wait_shell[TERM_WAITS]; // it is DESKTOP's shell
static Bool term_tile_shell[GUI_PANES_MAX]; // a reserved tile kept for a frame's shell TERM
static class Pane term_tile_keep;

// Notes task, a TERM just started on DESKTOP, whose window is still to come; shell for DESKTOP's
// shell. With every entry taken it is not noted: its window then takes the focus. An entry that
// still names task's id is an ended TERM's, whose id the new one took: it is forgotten.
static U0 TermWaitAdd(I32 task, Bool shell)
{
    for (I32 i = 0; i < TERM_WAITS; i++) {
        if (term_wait_task[i] == task) {
            term_wait_task[i] = 0;
        }
    }
    for (I32 i = 0; i < TERM_WAITS; i++) {
        if (!term_wait_task[i]) {
            term_wait_task[i] = task;
            term_wait_moved[i] = false;
            term_wait_shell[i] = shell;
            return;
        }
    }
}

// FocusSet gave the focus to another window: every awaited TERM window opens unfocused.
static U0 TermFocusMoved()
{
    for (I32 i = 0; i < TERM_WAITS; i++) {
        term_wait_moved[i] = true;
    }
}

// Whether sender's new window takes the focus: no, for an awaited TERM since whose start the focus
// moved. The TERM is no longer awaited.
static Bool TermWaitTakes(I32 sender)
{
    for (I32 i = 0; i < TERM_WAITS; i++) {
        if (term_wait_task[i] && term_wait_task[i] == sender && TermLive(sender)) {
            term_wait_task[i] = 0;
            return !term_wait_moved[i];
        }
    }
    return true;
}

#ifdef GUI_V2
// Once a second: forgets awaited TERMs that ended with no window, opening a text pane SHELL for
// DESKTOP's shell when DESKTOP shows (it waits until then).
static U0 TermWaitCheck(class GuiState *g)
{
    for (I32 i = 0; i < TERM_WAITS; i++) {
        if (!term_wait_task[i] || TermLive(term_wait_task[i]) || (term_wait_shell[i] && !ON_DESK(g))) {
            continue;
        }
        term_wait_task[i] = 0;
        if (!term_wait_shell[i] && !g->cmdline_message[0]) {
            // Unless the desktop refused its window and has said why (DeskOpen).
            CmdlineMessage(g, "No room for another window. Close one first", "");
        }
        if (term_wait_shell[i]) {
            "GUI term shell lost\n";
            I32 pane = PaneSplit(g, NULL, GUI_SHELL, NULL);
            if (pane >= 0 && g->focus < 0) {
                FocusSet(g, pane);
            }
        }
    }
}
#endif

// Ends the TERM that reserved tile i waits for, with its tree, when the tile is closed by hand
// before its window comes: the window would otherwise open later and switch to DESKTOP to show
// itself (SurfaceOpen), which the user who closed the tile does not expect.
static U0 TermTileClosed(class GuiState *g, I32 i)
{
    class Pane *p = &g->panes[i];

    if (p->used && p->kind == PANE_SHARED && p->reserved_task) {
        term_tile_shell[i] = false;
        if (TermLive(p->reserved_task)) {
            TaskTreeKill(p->reserved_task, true);
        }
    }
}

// Makes reserved tile i, which closes unclaimed, a text pane SHELL in place when it was kept for a
// frame's shell TERM. A TERM still running when its 5 s ran out is ended with its tree first, so its
// window cannot come later as a second shell. Returns whether it did; otherwise the tile is to close.
static Bool TermTileShell(class GuiState *g, I32 i)
{
    class Pane *p = &g->panes[i];
    class PaneKind kind;

    if (!term_tile_shell[i]) {
        return false;
    }
    term_tile_shell[i] = false;
    if (TermLive(p->reserved_task)) {
        TaskTreeKill(p->reserved_task, true);
    }
    memcpy(&term_tile_keep, p, sizeof(*p));
    memset(&kind, 0, sizeof(kind));
    kind.kind = PANE_TEXT;
    if (PaneOpen(p, i, GUI_SHELL, NULL, term_tile_keep.x, term_tile_keep.y, term_tile_keep.w, term_tile_keep.h,
                 &kind) != 0) {
        memcpy(p, &term_tile_keep, sizeof(*p));
        return false;
    }
    "GUI term shell lost\n";
    p->frame = term_tile_keep.frame;
    p->node = term_tile_keep.node;
    p->focused = term_tile_keep.focused;
    if (p->frame == g->frame) {
        g->dirty |= GUI_DIRTY_DESKTOP;
    }
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
