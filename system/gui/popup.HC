/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The image of a desktop object's menu (object_menu.HC) on V2: items 24 pixels high with a toolbar icon
// and smooth text, in the theme's toolkit roles. The GUI draws it in its own memory as it opens and, when
// the highlight moves, only the two items that change; the frame copies it over the windows through the
// staging ring (draw_ring.HC), so it needs no video memory of its own. The card lies on whole cells, and
// what the items leave of its height is shared above and below them.

#define POPUP_ITEM_H 24
#define POPUP_LINE_H 12
#define POPUP_COLS 22
#define POPUP_W (POPUP_COLS * GUI_CELL_W)
#define POPUP_ROWS_MAX 9
#define POPUP_ICON_X 10
#define POPUP_TEXT_X 36
#define POPUP_PLAIN 0 // the banks: an item's text, the highlighted one's and a disabled one's
#define POPUP_CHOSEN 1
#define POPUP_OFF 2

static U32 popup_words[POPUP_W * POPUP_ROWS_MAX * GUI_CELL_H / 4];
static U8 popup_banks[3][16];
static U32 popup_pairs; // the palette pairs its text uses (SmoothShown)
static I32 popup_item;  // the item the image shows highlighted
static Bool popup_fresh; // the image is still to be drawn

// Item i's top in the card, which for i past the last is where they end, and its height.
static I32 PopupTop(I32 i, I32 *h)
{
    I32 y = 0;
    I32 at = 0;

    for (I32 n = 0; n < drop.count; n++) {
        I32 one = MenuDropItem(n)->flags & GUI_MENU_SEPARATOR ? POPUP_LINE_H : POPUP_ITEM_H;
        if (n == i) {
            at = y;
            *h = one;
        }
        y += one;
    }
    return (drop.rows * GUI_CELL_H - y) / 2 + (i < drop.count ? at : y);
}

// The item at y in the card. The space at either end belongs to the item beside it.
static I32 PopupItemAt(I32 y)
{
    I32 h = 0;
    I32 i = 0;

    while (i < drop.count - 1 && y >= PopupTop(i, &h) + h) {
        i++;
    }
    return i;
}

static U0 PopupFill(I32 x, I32 y, I32 w, I32 h, U8 colour)
{
    U8 *row = (U8 *)popup_words + y * POPUP_W + x;

    for (; h > 0; h--, row += POPUP_W) {
        memset(row, colour, w);
    }
}

static U0 PopupText(I32 x, I32 y, U8 *text, U8 *bank)
{
    for (; *text; text++, x += GUI_CELL_W) {
        const U8 *from = aevum_smooth_font + 64 * *text;
        U8 *to = (U8 *)popup_words + y * POPUP_W + x;
        for (I32 row = 0; row < GUI_CELL_H; row++, from += 4, to += POPUP_W) {
            for (I32 i = 0; i < GUI_CELL_W; i++) {
                U32 cover = from[i >> 1] >> ((i & 1) << 2) & 15;
                if (cover) {
                    to[i] = bank[1 + cover * 14 / 15];
                }
            }
        }
    }
}

// The toolbar icon, from the stock surface, which has its disabled look beside it (stock.HC).
static U0 PopupIcon(I32 x, I32 y, I32 icon, Bool off)
{
    if (!pixmaps[0].id || icon < 0 || (icon + 1) * STOCK_SIDE > pixmaps[0].height) {
        return;
    }
    const U8 *from = pixmaps[0].pixels + icon * STOCK_SIDE * STOCK_W + (off ? STOCK_SIDE : 0);
    U8 *to = (U8 *)popup_words + y * POPUP_W + x;
    for (I32 row = 0; row < STOCK_SIDE; row++, from += STOCK_W, to += POPUP_W) {
        for (I32 i = 0; i < STOCK_SIDE; i++) {
            if (from[i] != STOCK_KEY) {
                to[i] = from[i];
            }
        }
    }
}

static U0 PopupItem(U8 *role, I32 i)
{
    GuiMenuItem *item = MenuDropItem(i);
    I32 h = 0;
    I32 y = PopupTop(i, &h);
    Bool off = (item->flags & GUI_MENU_DISABLED) != 0;
    Bool chosen = i == drop.item;

    if (item->flags & GUI_MENU_SEPARATOR) {
        PopupFill(6, y + h / 2 - 1, POPUP_W - 12, 1, role[MENU_DARK]);
        PopupFill(6, y + h / 2, POPUP_W - 12, 1, role[MENU_LIGHT]);
        return;
    }
    PopupFill(2, y, POPUP_W - 4, h, chosen ? role[MENU_SELECT] : role[MENU_BAR]);
    if (chosen && role[MENU_SELECT] == role[MENU_BAR]) {
        // A theme of two colours has none to spare for the highlight: a frame shows it.
        PopupFill(2, y, POPUP_W - 4, 1, role[MENU_INK]);
        PopupFill(2, y + h - 1, POPUP_W - 4, 1, role[MENU_INK]);
        PopupFill(2, y, 1, h, role[MENU_INK]);
        PopupFill(POPUP_W - 3, y, 1, h, role[MENU_INK]);
    }
    PopupIcon(POPUP_ICON_X, y + (h - STOCK_SIDE) / 2, ObjectMenuIcon(item->command), off);
    PopupText(POPUP_TEXT_X, y + (h - GUI_CELL_H) / 2, item->label,
              popup_banks[off ? POPUP_OFF : (chosen ? POPUP_CHOSEN : POPUP_PLAIN)]);
}

// As the card opens: its size in cells, and the colours of its text.
static U0 PopupOpen(class GuiState *g)
{
    U8 *role = g->theme.kit;
    I32 h = 0;

    drop.tall = true;
    drop.cols = POPUP_COLS;
    drop.rows = 0;
    for (I32 i = 0; i < drop.count; i++) {
        PopupTop(i, &h);
        drop.rows += h;
    }
    drop.rows = (drop.rows + GUI_CELL_H - 1) / GUI_CELL_H;
    popup_pairs = 0;
    SmoothRamp(popup_banks[POPUP_PLAIN], role[MENU_INK], role[MENU_BAR], &popup_pairs);
    SmoothRamp(popup_banks[POPUP_CHOSEN], role[MENU_SELECT_INK], role[MENU_SELECT], &popup_pairs);
    SmoothRamp(popup_banks[POPUP_OFF], role[MENU_DARK], role[MENU_BAR], &popup_pairs);
    StockIcons(g);
    popup_fresh = true;
}

// Brings the image up to date with the highlighted item.
static U0 PopupRender(class GuiState *g)
{
    U8 *role = g->theme.kit;
    I32 height = drop.rows * GUI_CELL_H;

    if (popup_fresh) {
        PopupFill(0, 0, POPUP_W, height, role[MENU_BAR]);
        PopupFill(0, 0, POPUP_W, 1, role[MENU_LIGHT]);
        PopupFill(0, 0, 1, height, role[MENU_LIGHT]);
        PopupFill(0, height - 1, POPUP_W, 1, role[MENU_DARK]);
        PopupFill(POPUP_W - 1, 0, 1, height, role[MENU_DARK]);
    }
    for (I32 i = 0; i < drop.count; i++) {
        if (popup_fresh || i == popup_item || i == drop.item) {
            PopupItem(role, i);
        }
    }
    popup_item = drop.item;
    popup_fresh = false;
}

// Copies the image to the card r of the frame, in bands that all fit one upload of the ring.
static U0 PopupPaint(CoreRect r)
{
    for (I32 y = 0; y < r.h; y += RING_ROWS) {
        I32 h = r.h - y < RING_ROWS ? r.h - y : RING_ROWS;
        I32 at[4] = {r.x, r.y + y, r.x + r.w, r.y + y + h};
        RingStage(back, (U8 *)popup_words + y * POPUP_W, POPUP_W, at, GPU_COPY, 0);
    }
    RingDrain(back);
}

// The palette pairs that must keep their shades while the card shows them.
static U32 PopupPairs()
{
    return drop.open && drop.tall ? popup_pairs : 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
