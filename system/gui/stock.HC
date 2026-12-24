/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The stock surfaces (GUI_SURFACE_STOCK), which every window can draw and none can free. Slot 0 is the
// toolbar icons: the atlas in one column and, beside each icon, how it looks disabled, in the theme's dark
// role. Slot 1 is the pictures of desktop objects, as the desktop draws them in the theme it has.

#define STOCK_ATLAS "/SYS/ICONS/TOOLBAR.ICN"
#define STOCK_SIDE 16
#define STOCK_W (2 * STOCK_SIDE)
#define STOCK_ICONS_MAX 32
#define STOCK_BYTES (STOCK_W * STOCK_SIDE * STOCK_ICONS_MAX)
#define STOCK_KEY 255 // no icon and no theme role uses it
#define STOCK_DARK 3  // LIBKIT's KIT_ROLE_DARK
#define OBJECT_ART_W 56
#define OBJECT_ART_H 48

// Draws the stock icons' disabled column: every second pixel of each icon, in the dark role.
static U0 StockDisabled(class GuiState *g)
{
    U8 *row = (U8 *)pixmaps[0].pixels;

    for (I32 y = 0; y < pixmaps[0].height; y++, row += STOCK_W) {
        for (I32 x = 0; x < STOCK_SIDE; x++) {
            Bool set = row[x] != STOCK_KEY && !((x + y) & 1);
            row[STOCK_SIDE + x] = set ? g->theme.kit[STOCK_DARK] : STOCK_KEY;
        }
    }
#ifdef GUI_V2
    pixmap_stale[0] = true;
#endif
}

// Reads the atlas (system/libkit/icons.py), whose index 0 is transparent, at the first request for it.
static Bool StockIcons(class GuiState *g)
{
    U32 count = 0;

    if (pixmaps[0].id) {
        return true;
    }
    // The file is its count of icons, then their pixels.
    U8 *atlas = malloc(4 + STOCK_BYTES / 2);
    U8 *image = NULL;
    if (atlas == NULL) {
        return false;
    }
    I32 size = FileReadAt(STOCK_ATLAS, atlas, 4 + STOCK_BYTES / 2, 0);
    if (size > 4) {
        memcpy(&count, atlas, 4);
    }
    if (count && count <= STOCK_ICONS_MAX && size == 4 + count * STOCK_SIDE * STOCK_SIDE) {
        image = malloc(count * STOCK_SIDE * STOCK_W);
    }
    if (image == NULL) {
        free(atlas);
        return false;
    }
    U8 *from = atlas + 4;
    for (I32 y = 0; y < count * STOCK_SIDE; y++) {
        for (I32 x = 0; x < STOCK_SIDE; x++, from++) {
            image[y * STOCK_W + x] = *from ? *from : STOCK_KEY;
        }
    }
    free(atlas);
    PixmapSet(0, 0, image, STOCK_W, count * STOCK_SIDE);
    StockDisabled(g);
    return true;
}

#ifdef GUI_V2
// The picture of icon number n as the desktop draws it in a look without pictures (DeskBackground): the
// theme's 8 by 8 icon, doubled, in a framed box with a shadow.
static U0 ObjectBox(class Theme *t, U8 *to, U8 *name)
{
    U32 stroke = SameColour(t, t->icon, t->body) ? t->title_text : t->icon;
    I32 icon = IconFind(t, name);

    for (I32 y = 0; y < OBJECT_ART_H; y++, to += OBJECT_ART_W * DESKTOP_ICONS) {
        for (I32 x = 0; x < OBJECT_ART_W; x++) {
            I32 u = x - 20;
            I32 v = y - 12;
            if (icon >= 0 && u >= 0 && u < 16 && v >= 0 && v < 16) {
                to[x] = t->icons[icon].rows[v / 2] >> (7 - u / 2) & 1 ? t->icon : t->body;
            } else if (x >= 10 && x < 46 && y >= 2 && y < 38) {
                to[x] = t->body;
            } else if (x >= 8 && x < 48 && y < 40) {
                to[x] = stroke;
            } else if (x >= 12 && x < 52 && y >= 4 && y < 44) {
                to[x] = t->icon_back;
            }
        }
    }
}

static U0 ObjectPictures(class Theme *t)
{
    U8 *names[DESKTOP_ICONS] = DESKTOP_ICON_NAMES;
    U8 *image = (U8 *)pixmaps[GUI_STOCK_OBJECTS].pixels;
    I32 width = OBJECT_ART_W * DESKTOP_ICONS;

    memset(image, STOCK_KEY, width * OBJECT_ART_H);
    if (Workstation(t)) {
        const U8 *from = art_data + 32 * GUI_WIDTH; // as ArtObject copies them, 0 transparent
        for (I32 i = 0; i < width * OBJECT_ART_H; i++) {
            U8 c = from[i / width * GUI_WIDTH + i % width];
            image[i] = c ? c : STOCK_KEY;
        }
    } else {
        for (I32 i = 0; i < DESKTOP_ICONS; i++) {
            ObjectBox(t, image + i * OBJECT_ART_W, names[i]);
        }
    }
    pixmap_stale[GUI_STOCK_OBJECTS] = true;
}
#endif

// The pictures of desktop objects, side by side, made at the first request for them.
static Bool StockObjects(class GuiState *g)
{
#ifdef GUI_V2
    I32 width = OBJECT_ART_W * DESKTOP_ICONS;

    if (pixmaps[GUI_STOCK_OBJECTS].id) {
        return true;
    }
    U8 *image = malloc(width * OBJECT_ART_H);
    if (image == NULL) {
        return false;
    }
    PixmapSet(GUI_STOCK_OBJECTS, 0, image, width, OBJECT_ART_H);
    ObjectPictures(&g->theme);
    return true;
#else
    return false; // only the V2 desktop has objects
#endif
}

// GUI_SURFACE_STOCK: the reply's data is a GuiSurfaceInfo.
static I32 StockGet(class GuiState *g, KMessage *msg)
{
    GuiSurfaceInfo info;
    U32 which = ~0u;

    if (msg->size == sizeof(which)) {
        memcpy(&which, msg->data, sizeof(which));
    }
    msg->size = 0;
    if (which >= STOCKS) {
        return KERR_INVALID;
    }
    if (which == GUI_STOCK_ICONS ? !StockIcons(g) : !StockObjects(g)) {
        return KERR_NOT_FOUND;
    }
    info.surface = pixmaps[which].id;
    info.width = pixmaps[which].width;
    info.height = pixmaps[which].height;
    info.key = STOCK_KEY;
    info.count = which == GUI_STOCK_ICONS ? info.height / STOCK_SIDE : info.width / OBJECT_ART_W;
    memcpy(msg->data, &info, sizeof(info));
    msg->size = sizeof(info);
    return 0;
}

// The theme has changed, and with it the disabled icons and the objects' pictures.
static U0 PixmapsTheme(class GuiState *g)
{
    if (pixmaps[0].id) {
        StockDisabled(g);
    }
#ifdef GUI_V2
    if (pixmaps[GUI_STOCK_OBJECTS].id) {
        ObjectPictures(&g->theme);
    }
#endif
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
