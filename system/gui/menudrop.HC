/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The open drop-down of the menu bar, a card under its title from row 1, one row an item, or a desktop
// object's menu at the pointer (object_menu.HC), whose card on V2 is an image (popup.HC). A drop-down's
// face, bevels, separators and highlight are raster in the painted page, drawn again after any
// repair that reaches the card, and its text is transparent cells over them, written after the
// window glyphs each frame, so neither a window's pixels nor its text can cover it. It casts the
// window shadow (shadows.HC). Closing damages the card and its shadow, which repairs what it hid.

// The toolkit roles it draws with (LIBKIT's KIT_ROLE_* order, theme.h).
#define MENU_INK 0
#define MENU_LIGHT 2
#define MENU_DARK 3
#define MENU_BAR 4
#define MENU_SELECT 8
#define MENU_SELECT_INK 9
#define MENU_ROWS (GUI_PANE_ROWS - 1) // items shown at most; later ones are left out
#define MENU_HIDDEN 16 // the GUI's own flag, past GUI_MENU_*'s: a - before a minimised window's item

class MenuDrop {
    Bool open;
    I32 pane;   // the window whose tree it shows, -1 for the Desktop menu, MENU_SYSTEM for the corner's,
                // MENU_OBJECT for a desktop object's
    I32 events; // that window's event port, and its tree's generation, when it opened
    U32 gen;
    I32 title;  // the title number it belongs to, -1 for the system corner's
    I32 first;  // the record of its first item, and the items shown
    I32 count;
    I32 item;   // the highlighted item, or -1
    I32 col;    // the card's first column and width in cells
    I32 cols;
    I32 row;    // its first row and height in cells
    I32 rows;
    Bool tall;  // it is an image, with items of more than a cell (popup.HC)
    Bool paint; // the raster card is to be drawn again
    Bool changed; // and the screen does not show it as it now is
};

static class MenuDrop drop;

static U0 PopupRender(class GuiState *g); // popup.HC
static U0 PopupPaint(CoreRect r);
static I32 PopupItemAt(I32 y);

static Bool MenuDropRect(CoreRect *r)
{
    r->x = drop.col * GUI_CELL_W;
    r->y = drop.row * GUI_CELL_H;
    r->w = drop.cols * GUI_CELL_W;
    r->h = drop.rows * GUI_CELL_H;
    return drop.open;
}

static class MenuTree *MenuDropTree()
{
    if (drop.pane == MENU_SYSTEM) {
        return &menu_system;
    }
    if (drop.pane == MENU_OBJECT) {
        return &menu_object;
    }
    return drop.pane < 0 ? MenuDesktop() : &menu_trees[drop.pane];
}

static GuiMenuItem *MenuDropItem(I32 i)
{
    return &MenuDropTree()->items[drop.first + i];
}

// Whether item i can be chosen: not a separator and not disabled.
static Bool MenuDropLive(I32 i)
{
    return !(MenuDropItem(i)->flags & (GUI_MENU_SEPARATOR | GUI_MENU_DISABLED));
}

// The width in cells: a blank, the longest label, two blanks and the longest key, then a blank.
static I32 MenuDropWidth()
{
    I32 label = 0;
    I32 key = 0;

    for (I32 i = 0; i < drop.count; i++) {
        GuiMenuItem *item = MenuDropItem(i);
        label = strlen(item->label) > label ? strlen(item->label) : label;
        key = strlen(item->key) > key ? strlen(item->key) : key;
    }
    label += key ? key + 4 : 2;
    return label < 12 ? 12 : label;
}

// Whole cells over the card r and its shadow, which reaches 8 pixels right and down.
static CoreRect MenuDropArea(CoreRect r)
{
    r.w = DeskClamp(r.w + GUI_CELL_W, 0, GUI_WIDTH - r.x);
    r.h = DeskClamp(r.h + GUI_CELL_H, 0, DESK_BOTTOM - r.y);
    return r;
}

static U0 MenuDropClose(class GuiState *g)
{
    CoreRect r;

    if (!MenuDropRect(&r)) {
        return;
    }
    LayoutDamage(MenuDropArea(r));
    drop.open = false;
    if (drop.pane != MENU_OBJECT) {
        g->dirty |= GUI_DIRTY_BAR;
    }
}

// The card looks different: it opened, or another item is highlighted.
static U0 MenuDropChanged(class GuiState *g)
{
    CoreRect r;

    if (drop.tall) {
        PopupRender(g);
    }
    drop.paint = true;
    drop.changed = true;
    if (MenuDropRect(&r) && !CompactDisplay()) {
        RasterDamage(r); // both pages
    }
}

// Shows the items after record of tree t, the tree of pane slot, closing any other card first. The
// caller places the card. Returns whether there are any.
static Bool MenuDropBegin(class GuiState *g, class MenuTree *t, I32 slot, I32 title, I32 record)
{
    MenuDropClose(g);
    if (record < 0 || !MenuItems(t, record)) {
        return false;
    }
    if (g->cmdline_focus && rows_gone) {
        CmdlineFocus(g, false); // the Run box closes: one card at a time (runbox.HC)
    }
    drop.pane = slot;
    drop.events = slot < 0 ? 0 : g->panes[slot].events;
    drop.gen = t->gen;
    drop.title = title;
    drop.first = record + 1;
    drop.count = MenuItems(t, record) < MENU_ROWS ? MenuItems(t, record) : MENU_ROWS;
    drop.item = -1;
    drop.tall = false;
    drop.open = true;
    return true;
}

// Opens the items after record of tree t, the tree of pane slot, as title number title, from column
// col or as far right as fits, closing any other first. A title without items opens nothing.
// Returns whether it opened.
static Bool MenuDropFrom(class GuiState *g, class MenuTree *t, I32 slot, I32 title, I32 record, I32 col)
{
    if (!MenuDropBegin(g, t, slot, title, record)) {
        return false;
    }
    drop.cols = MenuDropWidth();
    drop.col = col + drop.cols > GUI_COLUMNS ? GUI_COLUMNS - drop.cols : col;
    drop.row = 1;
    drop.rows = drop.count;
    MenuDropChanged(g);
    g->dirty |= GUI_DIRTY_BAR;
    return true;
}

// Opens title number title of the bar's tree from column col.
static Bool MenuDropOpen(class GuiState *g, I32 title, I32 col)
{
    I32 slot;
    class MenuTree *t = MenuShown(g, &slot);

    return MenuDropFrom(g, t, slot, title, MenuTitle(t, title), col);
}

// Whether the card's raster must be drawn after this frame's repair: it changed, or the repair
// reaches it.
static Bool MenuDropTouched(class GuiState *g)
{
    class Damage *d = &pages[draw_page];
    CoreRect r;
    CoreRect hit;

    if (!MenuDropRect(&r)) {
        return false;
    }
    for (I32 i = 0; i < d->count && !drop.paint; i++) {
        drop.paint = Intersect(r, d->area[i], &hit);
    }
    return drop.paint || g->raster_pages > 0 || d->count > DAMAGE_MAX;
}

// A card's bevel, as the menus and the Run box (runbox.HC) draw it over their face.
static U0 CardBevel(CoreRect r, U8 *role)
{
    ScreenFill(r.x, r.y, r.w, 1, role[MENU_LIGHT]);
    ScreenFill(r.x, r.y, 1, r.h, role[MENU_LIGHT]);
    ScreenFill(r.x, r.y + r.h - 1, r.w, 1, role[MENU_DARK]);
    ScreenFill(r.x + r.w - 1, r.y, 1, r.h, role[MENU_DARK]);
}

static U0 MenuDropPaint(class GuiState *g)
{
    U8 *role = g->theme.kit;
    CoreRect r;

    MenuDropRect(&r);
    drop.paint = false;
    if (drop.tall) {
        PopupPaint(r);
        return;
    }
    ScreenFill(r.x, r.y, r.w, r.h, role[MENU_BAR]);
    for (I32 i = 0; i < drop.count; i++) {
        I32 y = r.y + i * GUI_CELL_H;
        if (MenuDropItem(i)->flags & GUI_MENU_SEPARATOR) {
            ScreenFill(r.x + 4, y + 7, r.w - 8, 1, role[MENU_DARK]);
            ScreenFill(r.x + 4, y + 8, r.w - 8, 1, role[MENU_LIGHT]);
        } else if (i == drop.item) {
            ScreenFill(r.x + 2, y + 1, r.w - 4, GUI_CELL_H - 2, role[MENU_SELECT]);
        }
    }
    CardBevel(r, role);
}

// After the card is painted: has the frame show all of it when it changed. drawn says whether the draft
// held anything else before it: with no patch such a draft is shown whole anyway (CompactCompose).
static U0 MenuDropShow(Bool drawn)
{
    CoreRect r;

    if (drop.changed && MenuDropRect(&r) && CompactDisplay() && (raster_patch.w || !drawn)) {
        IncludeArea(&raster_patch, MenuDropArea(r));
    }
    drop.changed = false;
}

// The card's text, written again each frame over whatever the window glyphs left there.
static U0 MenuDropCells(class GuiState *g)
{
    U8 *role = g->theme.kit;

    if (!drop.open) {
        return;
    }
    if (drop.tall) {
        // Nothing but the image: blank whatever the window glyphs left over it.
        __builtin_fillw(chrome_row, COMPACT_EMPTY, drop.cols);
        for (I32 i = 0; i < drop.rows; i++) {
            ScreenCells(drop.col, drop.row + i, chrome_row, drop.cols);
        }
        return;
    }
    for (I32 i = 0; i < drop.count; i++) {
        GuiMenuItem *item = MenuDropItem(i);
        U32 ink = i == drop.item ? role[MENU_SELECT_INK] : role[MENU_INK];
        __builtin_fillw(chrome_row, COMPACT_EMPTY, drop.cols);
        if (item->flags & GUI_MENU_DISABLED) {
            ink = role[MENU_DARK];
        }
        if (!(item->flags & GUI_MENU_SEPARATOR)) {
            ArtText(1, item->label, ink);
            ArtText(drop.cols - 1 - strlen(item->key), item->key, ink);
        }
        if (item->flags & GUI_MENU_CHECKED) {
            ArtText(0, "*", ink);
        } else if (item->flags & MENU_HIDDEN) {
            ArtText(0, "-", ink);
        }
        ScreenCells(drop.col, drop.row + i, chrome_row, drop.cols);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
