/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */


// The shared ranges that the GUI holds between requests. A task holds a range once, however often it
// maps it, so a request that mapped one of these and closed it, or kept it for a second use, would take
// it from under the first. Every request that names a range asks here before it maps it.

// Whether the session itself holds handle: the clipboard's item, or the class list that the object
// server is to fill (registry.HC). True for 0 while either is empty.
static Bool SessionHolds(I32 handle)
{
    return handle == clipboard.handle || handle == registry_range;
}

// Whether a pane holds handle, or is named by it as a console is by its launch record.
static Bool PaneHolds(class GuiState *g, I32 handle)
{
    I32 i;

    for (i = 0; i < GUI_PANES_MAX; i++) {
        class Pane *p = &g->panes[i];
        if (p->used && (p->shared_id == handle || p->control == handle || p->draw_handle == handle)) {
            return true;
        }
    }
    return false;
}

static Bool RangeHeld(class GuiState *g, I32 handle)
{
    return SessionHolds(handle) || PaneHolds(g, handle);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
