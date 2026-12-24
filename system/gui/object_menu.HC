/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The menu of a desktop object, which a right press on it opens at the pointer: a drop-down (menudrop.HC)
// of its own tree, taking the same keys and clicks as the menu bar's. On V2 it is an image with icons
// (popup.HC), on emulator_2 a card of cells like the others. It holds the object's slot, so it closes as
// soon as the desktop's objects are scanned again or another folder or page shows.

#define OBJECT_MENU_OPEN 1
#define OBJECT_MENU_SHADOW 2
#define OBJECT_MENU_PIN 3
#define OBJECT_MENU_LISP 4
#define OBJECT_MENU_PROPS 5

static I32 object_menu_slot;
static U32 object_menu_serial;            // object_serial when it opened
static U8 object_menu_roles[THEME_KIT_ROLES]; // and the theme's colours

static U0 PopupOpen(class GuiState *g); // popup.HC

// The toolbar icon of an item of the menu.
static I32 ObjectMenuIcon(I32 command)
{
    I32 icons[5] = {1, 4, 13, 9, 17}; // LIBKIT's KIT_ICON_OPEN, COPY, ARROW_UP, RUN and GEAR

    return command >= OBJECT_MENU_OPEN && command <= OBJECT_MENU_PROPS ? icons[command - 1] : -1;
}

// Whether the open menu's object may no longer be the one it opened on, or its colours have changed.
static Bool ObjectMenuStale(class GuiState *g)
{
    return !ON_DESK(g) || held_window >= 0 || object_menu_serial != object_serial ||
           memcmp(object_menu_roles, g->theme.kit, sizeof(object_menu_roles));
}

static class MenuTree *ObjectMenuTree(class DeskObject *o)
{
    class MenuTree *t = &menu_object;
    Bool broken = o->error != NULL;

    t->count = 0;
    MenuRecord(t, 0, "Object", 0);
    MenuItem(t, "Open", OBJECT_MENU_OPEN, broken);
    MenuItem(t, "Make Shadow", OBJECT_MENU_SHADOW, broken);
    if (object_parent >= 0) {
        MenuItem(t, "Pin to Desktop", OBJECT_MENU_PIN, broken);
    }
    MenuItem(t, "Lisp Listener", OBJECT_MENU_LISP, false);
    MenuRecord(t, 1, "", 0);
    t->items[t->count - 1].flags = GUI_MENU_SEPARATOR;
    MenuItem(t, "Properties...", OBJECT_MENU_PROPS, false);
    t->gen = ++menu_serial;
    return t;
}

// Opens the menu of the object in slot at the pointer, or as near as keeps it above the taskbar.
static U0 ObjectMenuOpen(class GuiState *g, I32 slot)
{
    CmdlineFocus(g, false);
    if (!MenuDropBegin(g, ObjectMenuTree(&objects[slot]), MENU_OBJECT, -1, 0)) {
        return;
    }
    object_menu_slot = slot;
    object_menu_serial = object_serial;
    memcpy(object_menu_roles, g->theme.kit, sizeof(object_menu_roles));
    if (CompactDisplay()) {
        PopupOpen(g);
    } else {
        drop.rows = drop.count;
        drop.cols = MenuDropWidth();
    }
    drop.col = DeskClamp(g->pointer_x / GUI_CELL_W, 0, GUI_COLUMNS - drop.cols);
    drop.row = DeskClamp(g->pointer_y / GUI_CELL_H, 1, DESK_BOTTOM / GUI_CELL_H - drop.rows);
    MenuDropChanged(g);
}

// A right press with no menu open: opens the menu of the object under the pointer. Returns whether
// there is one, no window covering it and no window or program holding the pointer.
static Bool ObjectMenuPress(class GuiState *g)
{
    if (swallow || capture_port || held_window >= 0 || held_object >= 0 || DeskHit(g) >= 0) {
        return false;
    }
    I32 slot = ObjectHit(g);
    if (slot >= 0) {
        ObjectMenuOpen(g, slot);
    }
    return slot >= 0;
}

static U0 ObjectMenuChoose(class GuiState *g, I32 command)
{
    I32 slot = object_menu_slot;

    if (object_menu_serial != object_serial || !FolderUnchanged(slot)) {
        CmdlineMessage(g, "Desktop changed. Refresh with F10 desktop", "");
    } else if (command == OBJECT_MENU_OPEN) {
        ObjectOpen(g, slot);
    } else if (command == OBJECT_MENU_SHADOW) {
        ObjectShadow(g, slot, object_parent);
    } else if (command == OBJECT_MENU_PIN) {
        ObjectShadow(g, slot, -1);
    } else if (command == OBJECT_MENU_LISP) {
        ObjectListen(g, slot);
    } else if (command == OBJECT_MENU_PROPS) {
        PropsOpen(g, slot);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
