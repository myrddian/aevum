/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Menu trees (spec/abi/libgui-v1.md, global menu bar). A pixel window's tree is its last valid
// GUI_MENU_SET, kept with the window's event port, so it lapses when the slot holds another window.
// Each set takes a new generation from one counter, so a drop-down can tell that its tree was
// replaced. A window without a tree, and every other pane, shows the desktop's own Desktop menu,
// rebuilt when the frames change (MenuDesktopUpdate): Run..., which opens the Run box as F10 does
// (runbox.HC), New Shell, New Frame, disabled once every frame is in use, Close Pane, Arrange
// Windows and a Show item for every frame but DESKTOP. Close
// Pane stays enabled with nothing focused, when it does nothing, as close does: a menu that followed
// the focus would be rebuilt, and the bar redrawn, whenever the focus came or went, which cost a
// minimise a refresh (archive/research/perf-log.md, "Desktop menu items"). The system corner's tree
// (syscorner.HC) is the drop-down's pane MENU_SYSTEM.

#define MENU_NEW_SHELL 1
#define MENU_ARRANGE 2
#define MENU_NEW_FRAME 3
#define MENU_CLOSE 4
#define MENU_RUN 5
#define MENU_FRAME 16 // Show the frame numbered command - MENU_FRAME
#define MENU_SYSTEM -2
#define MENU_OBJECT -3 // a desktop object's menu (object_menu.HC)

class MenuTree {
    I32 events; // the window's event port when the tree was set, 0 for none
    U32 gen;
    I32 count;
    GuiMenuItem items[GUI_MENU_MAX];
};

static class MenuTree menu_trees[GUI_PANES_MAX];
static class MenuTree menu_desktop;
static class MenuTree menu_scratch; // a request's copy, checked before it replaces a tree
static class MenuTree menu_system;  // the system corner's, built as it opens
static class MenuTree menu_object;  // a desktop object's, built as it opens
static class MenuTree menu_built;   // the Desktop menu as the frames now are
static U32 menu_serial;
static I32 menu_frames = -1;        // the frame count menu_desktop was built for

static U0 MenuRecord(class MenuTree *t, U8 depth, U8 *label, I32 command)
{
    GuiMenuItem *item = &t->items[t->count++];

    memset(item, 0, sizeof(*item));
    item->depth = depth;
    item->command = command;
    strcpy(item->label, label);
}

// Records an item, disabled when off is set.
static U0 MenuItem(class MenuTree *t, U8 *label, I32 command, Bool off)
{
    MenuRecord(t, 1, label, command);
    t->items[t->count - 1].flags = off ? GUI_MENU_DISABLED : 0;
}

// Builds the Desktop menu for the frames there are, and replaces the shown one, with a new
// generation, only when it differs, so that an open Desktop menu closes when a frame comes or goes.
// MenuCheck calls this every frame. Frames are only ever added, never renamed or removed, so an
// unchanged count means an unchanged menu: rebuilding it every frame cost enough to halve the
// desktop's console refresh rate (archive/research/perf-log.md, "Desktop menu rebuild").
static U0 MenuDesktopUpdate(class GuiState *g)
{
    class MenuTree *t = &menu_built;
    U8 label[GUI_MENU_LABEL];

    if (g->frame_count == menu_frames) {
        return;
    }
    menu_frames = g->frame_count;
    t->count = 0;
    MenuRecord(t, 0, "&Desktop", 0);
    MenuRecord(t, 1, "Run...", MENU_RUN);
    strcpy(t->items[t->count - 1].key, "F10");
    MenuRecord(t, 1, "New Shell", MENU_NEW_SHELL);
    MenuItem(t, "New Frame", MENU_NEW_FRAME, g->frame_count >= GUI_FRAMES_MAX);
    MenuRecord(t, 1, "Close Pane", MENU_CLOSE);
    MenuRecord(t, 1, "Arrange Windows", MENU_ARRANGE);
    for (I32 i = 0; i < g->frame_count && t->count < GUI_MENU_MAX; i++) {
#ifdef GUI_V2
        if (g->frames[i].desktop) {
            continue;
        }
#endif
        strcpy(label, "Show ");
        strncpy(label + 5, g->frames[i].name, GUI_MENU_LABEL - 6);
        label[GUI_MENU_LABEL - 1] = 0;
        MenuRecord(t, 1, label, MENU_FRAME + i);
    }
    if (t->count != menu_desktop.count ||
        memcmp(t->items, menu_desktop.items, t->count * sizeof(GuiMenuItem))) {
        memcpy(menu_desktop.items, t->items, t->count * sizeof(GuiMenuItem));
        menu_desktop.count = t->count;
        menu_desktop.gen = ++menu_serial;
    }
}

static class MenuTree *MenuDesktop()
{
    if (!menu_desktop.count) {
        MenuDesktopUpdate(&gui);
    }
    return &menu_desktop;
}

// The tree of pane slot, or NULL when it has none of its own.
static class MenuTree *MenuOf(class GuiState *g, I32 slot)
{
    class Pane *p = slot >= 0 ? &g->panes[slot] : NULL;
    class MenuTree *t = slot >= 0 ? &menu_trees[slot] : NULL;

    if (p == NULL || !p->used || p->kind != PANE_SHARED || !t->count || t->events != p->events) {
        return NULL;
    }
    return t;
}

// The tree the bar shows: the focused window's, else the Desktop menu with *slot set to -1.
static class MenuTree *MenuShown(class GuiState *g, I32 *slot)
{
    class MenuTree *t = MenuOf(g, g->focus);

    *slot = t ? g->focus : -1;
    return t ? t : MenuDesktop();
}

// Whether text has its terminating zero within size bytes.
static Bool MenuText(U8 *text, I32 size)
{
    for (I32 i = 0; i < size; i++) {
        if (!text[i]) {
            return true;
        }
    }
    return false;
}

// Checks every record: depth 0 or 1, known flags, terminated fields, an APP record only first, a
// labelled title before any item.
static Bool MenuValid(class MenuTree *t)
{
    Bool titled = false;

    if (t->count < 0 || t->count > GUI_MENU_MAX) {
        return false;
    }
    for (I32 i = 0; i < t->count; i++) {
        GuiMenuItem *item = &t->items[i];
        U32 flags = item->flags;
        if (item->depth > 1 || (flags & ~15u) || !MenuText(item->label, GUI_MENU_LABEL) ||
            !MenuText(item->key, GUI_MENU_KEY)) {
            return false;
        }
        if (flags & GUI_MENU_APP) {
            if (i || item->depth || flags != GUI_MENU_APP || !item->label[0]) {
                return false;
            }
        } else if (!item->depth) {
            if (flags || !item->label[0]) {
                return false;
            }
            titled = true;
        } else if (!titled) {
            return false;
        }
        item->command &= 0xFFFFFF;
    }
    return true;
}

// The record of title number n (counting titles only), or -1.
static I32 MenuTitle(class MenuTree *t, I32 n)
{
    for (I32 i = 0; i < t->count; i++) {
        if (!t->items[i].depth && !(t->items[i].flags & GUI_MENU_APP) && n-- == 0) {
            return i;
        }
    }
    return -1;
}

// The items that follow record title, up to the next title.
static I32 MenuItems(class MenuTree *t, I32 title)
{
    I32 n = 0;

    while (title + 1 + n < t->count && t->items[title + 1 + n].depth) {
        n++;
    }
    return n;
}

// A title's label without its &, written to out, which holds GUI_MENU_LABEL bytes. Returns the
// column of the Alt letter within it, or -1.
static I32 MenuLabel(U8 *label, U8 *out)
{
    I32 mark = -1;
    I32 n = 0;

    for (I32 i = 0; label[i]; i++) {
        if (label[i] == '&' && label[i + 1] && mark < 0) {
            mark = n;
            continue;
        }
        out[n++] = label[i];
    }
    out[n] = 0;
    return mark;
}

// The title number whose Alt letter is the lower-case letter c, or -1.
static I32 MenuMnemonic(class MenuTree *t, U32 c)
{
    U8 label[GUI_MENU_LABEL];

    for (I32 n = 0; MenuTitle(t, n) >= 0; n++) {
        I32 mark = MenuLabel(t->items[MenuTitle(t, n)].label, label);
        if (mark >= 0 && (label[mark] | 0x20) == c) {
            return n;
        }
    }
    return -1;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
