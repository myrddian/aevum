/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// GUI_MENU_SET (gui.v1 type 15): a GuiMenuSet naming the sender's window by its image handle and a
// range holding the count and the records. The GUI copies the range, releases its mapping before
// replying and checks the copy (menu_tree.HC) before it replaces the window's tree. The range must
// be no window, launch record or clipboard item, since releasing it would drop that mapping too.
// V1 keeps the tree but has no bar to show it.

static I32 MenuCopy(KSharedRange *range)
{
    U8 *base;
    U32 count;

    if (range->size < 4 || range->size > 4 + GUI_MENU_MAX * sizeof(GuiMenuItem)) {
        return KERR_INVALID;
    }
    base = ShmMap(range->handle, range->offset, range->size);
    if (base == NULL) {
        return KERR_INVALID;
    }
    memcpy(&count, base, 4);
    if (count > GUI_MENU_MAX || range->size != 4 + count * sizeof(GuiMenuItem)) {
        ShmClose(range->handle);
        return KERR_INVALID;
    }
    menu_scratch.count = count;
    memcpy(menu_scratch.items, base + 4, count * sizeof(GuiMenuItem));
    ShmClose(range->handle);
    return MenuValid(&menu_scratch) ? 0 : KERR_INVALID;
}

static I32 MenuSet(class GuiState *g, KMessage *msg)
{
    GuiMenuSet set;
    class Pane *p;
    I32 slot;
    I32 result;

    if (msg->size != sizeof(set)) {
        return KERR_INVALID;
    }
    memcpy(&set, msg->data, sizeof(set));
    slot = SurfaceFind(g, set.window);
    if (slot < 0) {
        return KERR_NOT_FOUND;
    }
    p = &g->panes[slot];
    if (p->task != msg->sender || ClientPort(p->task) != p->events || set.tree.handle <= 0 ||
        SurfaceInUse(g, set.tree.handle)) {
        return KERR_INVALID;
    }
    result = MenuCopy(&set.tree);
    if (result != 0) {
        return result;
    }
    memcpy(menu_trees[slot].items, menu_scratch.items, menu_scratch.count * sizeof(GuiMenuItem));
    menu_trees[slot].count = menu_scratch.count;
    menu_trees[slot].events = p->events;
    menu_trees[slot].gen = ++menu_serial;
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
