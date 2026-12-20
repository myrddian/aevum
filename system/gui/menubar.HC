/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../include/software_font.h"

// The global menu bar: row 0 of DESKTOP in the workstation look (chrome.HC's ArtBar). From column 1
// it shows the bar's tree (menu_tree.HC): its application name in bold, then a button for each
// title, its label after a blank with the Alt letter underlined on the bottom pixel row. The open title is in the
// select colours. Titles that would reach the System corner's gear (syscorner.HC), drawn at the
// right end, or a message, are left out. A message (runbox.HC) is right-aligned before the gear, in
// place of the emblem. The name is a small image drawn in software, kept in two halves of one
// VRAM range so that a new name never overwrites one that a draft still in flight copies.

#define MENU_NAME_W 184 // 23 bold glyphs, the longest a label holds
#define MENU_NAME_BYTES (MENU_NAME_W * GUI_CELL_H)

static CoreResource name_pixels;
static CoreView name_views[2];
static U8 name_data[MENU_NAME_BYTES];
static U8 name_shown[2][GUI_MENU_LABEL];
static I32 name_page;
static U32 name_ink;

// The column after the last a title may take, a cell clear of the gear and of a message, which has
// priority over the titles that would reach it (runbox.HC).
static I32 MenuBarEnd(class GuiState *g)
{
    I32 note = BarNoteWidth();

    return SYS_GEAR_X / GUI_CELL_W - 1 - (note ? note + 1 : 0);
}

// Where title number n's button starts and how wide it is, in cells: a blank and its label, so that
// one blank parts the titles. Returns false when there is no such title or it does not fit.
static Bool MenuBarButton(class GuiState *g, class MenuTree *t, I32 n, I32 *start, I32 *width)
{
    U8 label[GUI_MENU_LABEL];
    I32 x = 1;

    if (t->count && (t->items[0].flags & GUI_MENU_APP)) {
        x += strlen(t->items[0].label);
    }
    for (I32 i = 0; i <= n; i++) {
        I32 record = MenuTitle(t, i);
        if (record < 0) {
            return false;
        }
        MenuLabel(t->items[record].label, label);
        *start = x;
        *width = strlen(label) + 1;
        x += *width;
    }
    return x < MenuBarEnd(g);
}

// The title number whose button holds pixel column x, or -1.
static I32 MenuBarHit(class GuiState *g, I32 x)
{
    I32 slot;
    class MenuTree *t = MenuShown(g, &slot);
    I32 start;
    I32 width;

    for (I32 n = 0; MenuBarButton(g, t, n, &start, &width); n++) {
        if (x / GUI_CELL_W >= start && x / GUI_CELL_W < start + width) {
            return n;
        }
    }
    return -1;
}

// Bold: each glyph row with its pixels doubled one column right, within the cell.
static U0 MenuNameRender(U8 *name, U32 ink)
{
    const volatile U8 *font = software_font();

    memset(name_data, 0, sizeof(name_data));
    for (I32 i = 0; name[i] && i < MENU_NAME_W / GUI_CELL_W; i++) {
        for (I32 r = 0; r < GUI_CELL_H; r++) {
            U32 bits = font[name[i] * GUI_CELL_H + r];
            bits |= bits >> 1;
            for (I32 b = 0; b < GUI_CELL_W; b++) {
                if (bits & (128u >> b)) {
                    name_data[r * MENU_NAME_W + i * GUI_CELL_W + b] = ink;
                }
            }
        }
    }
}

// The application name in bold at pixel x of row 0, over the bar's face.
static U0 MenuName(U8 *name, I32 x, U32 ink)
{
    CoreSurface info;

    if (!name_pixels && !failure) {
        failure = core_alloc(display, CORE_VRAM, 2 * MENU_NAME_BYTES, 0, &name_pixels);
    }
    for (I32 k = 0; k < 2 && !failure; k++) {
        if (!name_views[k] || core_view_info(display, name_views[k], &info)) {
            CoreSurface s = {k * MENU_NAME_BYTES, MENU_NAME_W, GUI_CELL_H, MENU_NAME_W, 8, CORE_VRAM, 0, 0};
            failure = core_view(display, name_pixels, &s, &name_views[k]);
            name_shown[k][0] = 0;
        }
    }
    if (!failure && (strcmp(name, name_shown[name_page]) || ink != name_ink)) {
        name_page ^= 1;
        name_ink = ink;
        MenuNameRender(name, ink);
        failure = core_upload(display, name_pixels, name_page * MENU_NAME_BYTES, name_data, MENU_NAME_BYTES, NULL);
        strcpy(name_shown[name_page], name);
    }
    CoreRect src = {0, 0, strlen(name) * GUI_CELL_W, GUI_CELL_H};
    if (ScreenDraft()) {
        failure = draw_key(&draft, back, x, 0, name_views[name_page], src, 0, 0);
    }
}

static U0 MenuBarDraw(class GuiState *g)
{
    U8 *role = g->theme.kit;
    U8 label[GUI_MENU_LABEL];
    I32 slot;
    class MenuTree *t = MenuShown(g, &slot);
    I32 start = 0;
    I32 width = 0;
    I32 n;

    ScreenFill(0, 0, GUI_WIDTH, GUI_CELL_H, role[MENU_BAR]);
    __builtin_fillw(chrome_row, COMPACT_EMPTY, GUI_COLUMNS);
    if (t->count && (t->items[0].flags & GUI_MENU_APP)) {
        MenuName(t->items[0].label, GUI_CELL_W, role[MENU_INK]);
    }
    for (n = 0; MenuBarButton(g, t, n, &start, &width); n++) {
        I32 mark = MenuLabel(t->items[MenuTitle(t, n)].label, label);
        Bool open = drop.open && drop.title == n;
        U32 ink = open ? role[MENU_SELECT_INK] : role[MENU_INK];
        if (open) {
            ScreenFill(start * GUI_CELL_W, 0, (width + 1) * GUI_CELL_W, GUI_CELL_H, role[MENU_SELECT]);
        }
        ArtText(start + 1, label, ink);
        if (mark >= 0) {
            ScreenFill((start + 1 + mark) * GUI_CELL_W, GUI_CELL_H - 1, GUI_CELL_W, 1, ink);
        }
    }
    if (!BarNote(SYS_GEAR_X / GUI_CELL_W - 1, role[MENU_INK], -1) && start + width < 58) {
        ArtEmblem();
        ArtText(61, "CONS-32", 64);
    }
    SysGearDraw(g, drop.open && drop.pane == MENU_SYSTEM, role[MENU_INK]);
    RowPut(GUI_BAR_ROW);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
