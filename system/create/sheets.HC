/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The world's art as surfaces of the studio's window, which the desktop keeps in video memory. A
// surface is drawn at its own size, so the tiles' sheet holds the 16 tiles in a row at each scale from
// 1 to 4, one row under another, and a sprite bank's sheet its frames in a row, each ART_FRAME pixels
// square. A sheet is loaded when it is first drawn and freed when an import changes its art. The map's
// sheet is a picture of the whole map, since a command for each of its 300 cells costs more than that
// picture does. Cells painted since are drawn over it from the tiles, until they are many. Where the
// desktop has no room for a sheet, or the window draws in pixels, the art is drawn as pixels (Preview).
#define ART_FRAME 64
#define TILE_SCALES 4
#define SHEET_TILES 0
#define SHEET_MAP 1
#define SHEET_SPRITES 2 // and the bank
#define MAP_PAINTED 48  // the most cells drawn over the map's picture

static I32 sheets[SHEET_SPRITES + BANKS]; // a surface, 0 for one to load, or why it was refused
static U8 pictured[MAP_H][MAP_W];         // the map in its picture, and the scale
static I32 pictured_scale;

// The art of sheet i changed.
static U0 SheetDrop(I32 i)
{
    if (sheets[i] > 0) {
        gui_surface_free(kit_window_gui(studio), sheets[i]);
    }
    sheets[i] = 0;
    if (i == SHEET_TILES) {
        SheetDrop(SHEET_MAP);
    }
}

// The window closed, and its surfaces with it.
static U0 SheetsForget()
{
    memset(sheets, 0, sizeof(sheets));
}

// The side by side indices at src, each scale pixels square, into rows of stride bytes from to.
static U0 Enlarge(U8 *to, I32 stride, const U8 *src, I32 side, I32 scale)
{
    for (I32 v = 0; v < side; v++) {
        for (I32 u = 0; u < side; u++) {
            __builtin_fillb(to + u * scale, *src++, scale);
        }
        for (I32 k = 1; k < scale; k++) {
            memcpy(to + k * stride, to, side * scale);
        }
        to += scale * stride;
    }
}

// Where the tiles at a scale start in their sheet: under the rows of the smaller scales.
static I32 TileRow(I32 scale)
{
    return 4 * scale * (scale - 1);
}

static U0 SheetFill(U8 *to, I32 stride, I32 i)
{
    if (i == SHEET_TILES) {
        for (I32 scale = 1; scale <= TILE_SCALES; scale++) {
            for (I32 t = 0; t < TILES; t++) {
                Enlarge(to + TileRow(scale) * stride + t * 8 * scale, stride, world.tiles[t], 8, scale);
            }
        }
        return;
    }
    if (i == SHEET_MAP) {
        I32 cell = 8 * pictured_scale;
        for (I32 at = 0; at < MAP_W * MAP_H; at++) {
            U8 *corner = to + at / MAP_W * cell * stride + at % MAP_W * cell;
            Enlarge(corner, stride, world.tiles[pictured[at / MAP_W][at % MAP_W]], 8, pictured_scale);
        }
        return;
    }
    Art *a = &world.art[i - SHEET_SPRITES];
    for (I32 f = 0; f < a->frames; f++) {
        Enlarge(to + f * ART_FRAME, stride, a->pixels[f], a->side, ART_FRAME / a->side);
    }
}

static U0 SheetSize(I32 i, I32 *w, I32 *h)
{
    if (i == SHEET_TILES) {
        *w = TILES * 8 * TILE_SCALES;
        *h = TileRow(TILE_SCALES + 1);
    } else if (i == SHEET_MAP) {
        *w = MAP_W * 8 * pictured_scale;
        *h = MAP_H * 8 * pictured_scale;
    } else {
        *w = world.art[i - SHEET_SPRITES].frames * ART_FRAME;
        *h = ART_FRAME;
    }
}

// The surface of sheet i, loaded if need be, or a number that is none.
static I32 Sheet(I32 i)
{
    I32 w;
    I32 h;

    if (!sheets[i]) {
        SheetSize(i, &w, &h);
        U8 *image = malloc(w * h);
        sheets[i] = KERR_NO_SPACE;
        if (image) {
            memset(image, 0, w * h);
            SheetFill(image, w, i);
            sheets[i] = gui_surface_load(kit_window_gui(studio), image, w, w, h);
            free(image);
        }
    }
    return sheets[i];
}

// The side by side square of sheet i from (sx, sy), with its corner at (x, y). False when the canvas
// or the desktop takes no surface.
static Bool SheetDraw(KitCanvas *canvas, I32 i, I32 sx, I32 sy, I32 side, I32 x, I32 y)
{
    KitRect from;
    from.x = sx;
    from.y = sy;
    from.w = side;
    from.h = side;
    return canvas->list && kit_surface(canvas, Sheet(i), from, x, y, -1);
}

// Tile t at (x, y), each of its pixels scale square.
static U0 TileDraw(KitCanvas *canvas, I32 t, I32 x, I32 y, I32 scale)
{
    if (!SheetDraw(canvas, SHEET_TILES, t * 8 * scale, TileRow(scale), 8 * scale, x, y)) {
        Preview(canvas, world.tiles[t], 8, x, y, scale);
    }
}

// The map's picture at (x, y), taken again when its scale or too many cells have changed. False when
// there is none, and every cell is to be drawn.
static Bool MapPicture(KitCanvas *canvas, I32 x, I32 y, I32 scale)
{
    KitRect all;
    I32 painted = 0;

    if (!canvas->list) {
        return false;
    }
    for (I32 i = 0; i < MAP_W * MAP_H; i++) {
        painted += pictured[i / MAP_W][i % MAP_W] != world.map[i / MAP_W][i % MAP_W];
    }
    if (!sheets[SHEET_MAP] || pictured_scale != scale || painted > MAP_PAINTED) {
        SheetDrop(SHEET_MAP);
        memcpy(pictured, world.map, sizeof(pictured));
        pictured_scale = scale;
    }
    all.x = 0;
    all.y = 0;
    SheetSize(SHEET_MAP, &all.w, &all.h);
    return kit_surface(canvas, Sheet(SHEET_MAP), all, x, y, -1);
}

// Frame f of a sprite bank at (x, y), ART_FRAME pixels square.
static U0 FrameDraw(KitCanvas *canvas, I32 b, I32 f, I32 x, I32 y)
{
    Art *a = &world.art[b];
    if (!SheetDraw(canvas, SHEET_SPRITES + b, f * ART_FRAME, 0, ART_FRAME, x, y)) {
        Preview(canvas, a->pixels[f], a->side, x, y, ART_FRAME / a->side);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
