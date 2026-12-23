/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Surfaces (gui.v1 types 22 to 24, spec/abi/libgui-v1.md): images the GUI holds, which a draw list copies
// from by their handles (DL_SURFACE). There is one kind so far, the pixmap: palette indices a program
// loads once and need not keep. The GUI keeps each in its own memory, since a full-screen program can
// take all of video memory, and on V2 also in video memory as far as there is room (pixmap_gpu.HC).
//
// A surface belongs to the window it was loaded for, which its events port names, as port handles are
// never reused. Only that window's lists can draw it, and it goes with the window however that ends
// (PaneEnd). Slot 0 is the stock surface of toolbar icons, which every window can draw: the atlas in
// one column and, beside each icon, how it looks disabled, in the theme's dark role.
#include "../drawlist/drawlist.h"

#define PIXMAPS 32
#define STOCK_ATLAS "/SYS/ICONS/TOOLBAR.ICN"
#define STOCK_SIDE 16
#define STOCK_W (2 * STOCK_SIDE)
#define STOCK_ICONS_MAX 32
#define STOCK_BYTES (STOCK_W * STOCK_SIDE * STOCK_ICONS_MAX)
#define STOCK_KEY 255 // no icon and no theme role uses it
#define STOCK_DARK 3  // LIBKIT's KIT_ROLE_DARK

static DlSurface pixmaps[PIXMAPS];
static U32 pixmap_serial;
#ifdef GUI_V2
static CoreResource pixmap_vram[PIXMAPS]; // its copy in video memory, or 0
static CoreView pixmap_views[PIXMAPS];
static Bool pixmap_stale[PIXMAPS];        // that copy is to be made again
static Bool pixmaps_gone;                 // a freed one still has its video memory (PixmapsRelease)
#endif

static I32 SurfaceFind(class GuiState *g, I32 handle);
static Bool SurfaceInUse(class GuiState *g, I32 handle);

static U0 PixmapSet(I32 i, I32 owner, U8 *image, I32 w, I32 h)
{
    DlSurface *s = &pixmaps[i];

    pixmap_serial = pixmap_serial % 0x3FFFFF + 1;
    s->id = pixmap_serial * PIXMAPS + i;
    s->owner = owner;
    s->pixels = image;
    s->width = w;
    s->height = h;
    s->stride = (w + 3) & ~3;
#ifdef GUI_V2
    pixmap_stale[i] = true;
#endif
}

static U0 PixmapFree(I32 i)
{
    free((U8 *)pixmaps[i].pixels);
    memset(&pixmaps[i], 0, sizeof(DlSurface));
#ifdef GUI_V2
    pixmaps_gone = pixmaps_gone || pixmap_vram[i];
#endif
}

// A window has ended: its surfaces go.
static U0 PixmapsEnd(I32 owner)
{
    for (I32 i = 1; i < PIXMAPS && owner > 0; i++) {
        if (pixmaps[i].id && pixmaps[i].owner == owner) {
            PixmapFree(i);
        }
    }
}

// A slot for bytes more of owner's: KERR_NO_SPACE when it has its share, or no slot is free.
static I32 PixmapSlot(I32 owner, I32 bytes)
{
    I32 count = 0;
    I32 slot = KERR_NO_SPACE;

    for (I32 i = 1; i < PIXMAPS; i++) {
        DlSurface *s = &pixmaps[i];
        if (s->id && s->owner == owner) {
            count++;
            bytes += s->stride * s->height;
        }
        Bool open = !s->id;
#ifdef GUI_V2
        open = open && !pixmap_vram[i];
#endif
        if (open && slot < 0) {
            slot = i;
        }
    }
    return count < GUI_SURFACES && bytes <= GUI_SURFACE_BYTES ? slot : KERR_NO_SPACE;
}

// The events port of the sender's window that handle names, or a negative KERR.
static I32 PixmapOwner(class GuiState *g, KMessage *msg, I32 handle)
{
    I32 slot = SurfaceFind(g, handle);

    if (slot < 0) {
        return KERR_NOT_FOUND;
    }
    class Pane *p = &g->panes[slot];
    return p->task == msg->sender && ClientPort(p->task) == p->events ? p->events : KERR_INVALID;
}

// GUI_SURFACE_LOAD: the new surface's handle, or a negative KERR.
static I32 PixmapLoad(class GuiState *g, KMessage *msg)
{
    GuiSurfaceLoad req;

    if (msg->size != sizeof(req)) {
        return KERR_INVALID;
    }
    memcpy(&req, msg->data, sizeof(req));
    I32 owner = PixmapOwner(g, msg, req.window);
    if (owner < 0) {
        return owner;
    }
    if (req.kind != GUI_KIND_PIXMAP || req.width < 1 || req.width > GUI_SURFACE_SIDE || req.height < 1 ||
        req.height > GUI_SURFACE_SIDE || req.pixels.handle <= 0 || req.pixels.offset ||
        SurfaceInUse(g, req.pixels.handle)) {
        return KERR_INVALID;
    }
    I32 bytes = ((req.width + 3) & ~3) * req.height;
    if (req.pixels.size != bytes) {
        return KERR_INVALID;
    }
    I32 slot = PixmapSlot(owner, bytes);
    if (slot < 0) {
        return slot;
    }
    U8 *image = malloc(bytes);
    if (image == NULL) {
        return KERR_NO_SPACE;
    }
    U8 *from = ShareMap(req.pixels.handle, bytes);
    if (from == NULL) {
        free(image);
        return KERR_INVALID;
    }
    memcpy(image, from, bytes);
    ShmClose(req.pixels.handle);
    PixmapSet(slot, owner, image, req.width, req.height);
    return pixmaps[slot].id;
}

static I32 PixmapDrop(class GuiState *g, KMessage *msg)
{
    GuiSurfaceFree req;

    if (msg->size != sizeof(req)) {
        return KERR_INVALID;
    }
    memcpy(&req, msg->data, sizeof(req));
    I32 owner = PixmapOwner(g, msg, req.window);
    if (owner < 0) {
        return owner;
    }
    const DlSurface *s = dl_surface_find(pixmaps, PIXMAPS, owner, req.surface);
    if (s == NULL || s == pixmaps) {
        return KERR_NOT_FOUND;
    }
    PixmapFree(s - pixmaps);
    return 0;
}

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

// GUI_SURFACE_STOCK: the reply's data is a GuiSurfaceInfo.
static I32 StockGet(class GuiState *g, KMessage *msg)
{
    GuiSurfaceInfo info;
    U32 which = ~0u;

    if (msg->size == sizeof(which)) {
        memcpy(&which, msg->data, sizeof(which));
    }
    msg->size = 0;
    if (which != GUI_STOCK_ICONS) {
        return KERR_INVALID;
    }
    if (!StockIcons(g)) {
        return KERR_NOT_FOUND;
    }
    info.surface = pixmaps[0].id;
    info.width = pixmaps[0].width;
    info.height = pixmaps[0].height;
    info.key = STOCK_KEY;
    info.count = pixmaps[0].height / STOCK_SIDE;
    memcpy(msg->data, &info, sizeof(info));
    msg->size = sizeof(info);
    return 0;
}

// The theme has changed, and with it the disabled icons.
static U0 PixmapsTheme(class GuiState *g)
{
    if (pixmaps[0].id) {
        StockDisabled(g);
    }
}

static I32 PixmapRequest(class GuiState *g, KMessage *msg)
{
    I32 result;

    if (msg->type == GUI_SURFACE_STOCK) {
        return StockGet(g, msg);
    }
    result = msg->type == GUI_SURFACE_LOAD ? PixmapLoad(g, msg) : PixmapDrop(g, msg);
    msg->size = 0;
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
