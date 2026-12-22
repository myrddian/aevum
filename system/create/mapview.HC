/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The map document, a MapView: the 20 by 15 map over the palette of its 16 tiles. A press on a
// cell paints it with the brush, or with the right button erases it to tile 0, and a drag paints
// or erases on. Each stroke can be undone, 16 deep. A swatch, or a key 0 to F, picks the brush,
// which is also the Tiles document's selected tile; Z undoes. The view is 8 pixels in from its
// area: the map in cells of 8 pixels times a scale of 1 to 3 that fits, then 8 pixels under it the
// swatches, 30 pixels apart in as many columns as fit, up to 16, in rows 46 pixels apart.
#define SWATCH 30
#define SWATCH_ROW 46

// Picks the brush. The map's palette and the Tiles view both show it, and a split can show both,
// so a change redraws the whole window rather than the view that made it.
static U0 BrushPick(I32 i)
{
    if (i != brush) {
        brush = i;
        StudioDamage();
    }
}

class MapView {
    KitObject base;
    I32 scale, cols;
};

static U8 map_history[16][MAP_W * MAP_H];
static I32 undo_at, undo_count;
static Bool painting, eraser;
static I32 last_x, last_y;

static U0 RememberMap()
{
    memcpy(map_history[undo_at], world.map, sizeof(world.map));
    undo_at = (undo_at + 1) % 16;
    if (undo_count < 16) {
        undo_count++;
    }
}

static U0 UndoMap()
{
    if (undo_count) {
        undo_count--;
        undo_at = (undo_at + 15) % 16;
        memcpy(world.map, map_history[undo_at], sizeof(world.map));
        changed = true;
        notice = "STROKE UNDONE";
    }
}

static U0 MapInit(KitObject *self)
{
    ((class MapView *)self)->scale = 1;
    ((class MapView *)self)->cols = TILES;
}

static U0 MapPlace(KitObject *self, KitRect area)
{
    class MapView *m = (class MapView *)self;
    I32 cols = (area.w - 16) / SWATCH;
    m->cols = cols < 1 ? 1 : cols > TILES ? TILES : cols;
    I32 rows = (TILES + m->cols - 1) / m->cols;
    I32 across = (area.w - 16) / (MAP_W * 8);
    I32 down = (area.h - 24 - SWATCH_ROW * rows) / (MAP_H * 8);
    I32 scale = across < down ? across : down;
    m->scale = scale < 1 ? 1 : scale > 3 ? 3 : scale;
}

static U0 MapMeasure(KitObject *self, KitSize *wanted)
{
    wanted->w = MAP_W * 8 + 16;
    wanted->h = MAP_H * 8 + 24 + SWATCH_ROW * 2;
}

// Each tile row is scaled once per draw, and each row of cells is built from them as a line of
// indices, copied scale times.
static U0 MapCells(KitCanvas *canvas, I32 x, I32 y, I32 scale)
{
    static U8 scaled[TILES][8][24];
    U8 line[LINE_MAX];
    I32 cell = 8 * scale;
    for (I32 i = 0; i < TILES; i++) {
        for (I32 v = 0; v < 8; v++) {
            for (I32 u = 0; u < 8; u++) {
                __builtin_fillb(scaled[i][v] + u * scale, world.tiles[i][v * 8 + u], scale);
            }
        }
    }
    for (I32 row = 0; row < MAP_H; row++) {
        for (I32 v = 0; v < 8; v++) {
            for (I32 col = 0; col < MAP_W; col++) {
                memcpy(line + col * cell, scaled[world.map[row][col]][v], cell);
            }
            for (I32 k = 0; k < scale; k++) {
                ContentLine(canvas, x, y + row * cell + v * scale + k, line, MAP_W * cell);
            }
        }
    }
    ContentDone(canvas, x, y, MAP_W * cell, MAP_H * cell);
}

static U0 MapPalette(KitCanvas *canvas, class MapView *m, I32 x, I32 y)
{
    U8 label[] = "0";
    for (I32 i = 0; i < TILES; i++) {
        I32 sx = x + SWATCH * (i % m->cols);
        I32 sy = y + SWATCH_ROW * (i / m->cols);
        Preview(canvas, world.tiles[i], 8, sx + 2, sy + 2, 3);
        Outline(canvas, sx, sy, 28, 28, i == brush ? KIT_ROLE_ACCENT : KIT_ROLE_DARK);
        label[0] = hex[i];
        kit_text(canvas, sx + 10, sy + 29, label, i == brush ? KIT_ROLE_ACCENT : KIT_ROLE_PANE_INK,
                 KIT_ROLE_PANE);
    }
}

static U0 MapDraw(KitObject *self, KitCanvas *canvas)
{
    class MapView *m = (class MapView *)self;
    KitRect a = self->area;
    I32 side = 8 * m->scale;
    kit_fill(canvas, a, KIT_ROLE_PANE);
    MapCells(canvas, a.x + 8, a.y + 8, m->scale);
    Outline(canvas, a.x + 7, a.y + 7, MAP_W * side + 2, MAP_H * side + 2, KIT_ROLE_DARK);
    MapPalette(canvas, m, a.x + 8, a.y + 16 + MAP_H * side);
}

// Marks the cells from (x0, y0) to (x1, y1), corners either way round, as changed.
static U0 MapChanged(class MapView *m, I32 x0, I32 y0, I32 x1, I32 y1)
{
    I32 side = 8 * m->scale;
    KitRect r;
    r.x = m->base.area.x + 8 + side * (x0 < x1 ? x0 : x1);
    r.y = m->base.area.y + 8 + side * (y0 < y1 ? y0 : y1);
    r.w = side * ((x0 < x1 ? x1 - x0 : x0 - x1) + 1);
    r.h = side * ((y0 < y1 ? y1 - y0 : y0 - y1) + 1);
    kit_damage(r);
}

// Paints the cell under (px, py) and, while a drag goes on, the cells on the line from the last
// one, as the desktop coalesces pointer motion, and marks the cells it painted.
static U0 Dab(class MapView *m, I32 px, I32 py)
{
    I32 side = 8 * m->scale;
    I32 x = (px - m->base.area.x - 8) / side;
    I32 y = (py - m->base.area.y - 8) / side;
    I32 dx = x - last_x;
    I32 dy = y - last_y;
    I32 steps = dx < 0 ? -dx : dx;
    I32 height = dy < 0 ? -dy : dy;
    U8 ink = eraser ? 0 : brush;
    if (height > steps) {
        steps = height;
    }
    if (painting) {
        for (I32 i = 1; i < steps; i++) {
            world.map[last_y + dy * i / steps][last_x + dx * i / steps] = ink;
        }
        MapChanged(m, last_x, last_y, x, y);
    } else {
        MapChanged(m, x, y, x, y);
    }
    last_x = x;
    last_y = y;
    world.map[y][x] = ink;
    changed = true;
    notice = "MAP EDITED";
}

static Bool MapOn(class MapView *m, I32 x, I32 y)
{
    KitRect map;
    map.x = m->base.area.x + 8;
    map.y = m->base.area.y + 8;
    map.w = MAP_W * 8 * m->scale;
    map.h = MAP_H * 8 * m->scale;
    return Inside(map, x, y);
}

// A press on the map starts a stroke, with the right button an erasing one; on a swatch it picks
// the brush. Either makes the map the active document.
static Bool MapPress(class MapView *m, const KitEvent *e)
{
    KitRect a = m->base.area;
    I32 top = a.y + 16 + MAP_H * 8 * m->scale;
    I32 slot = ViewFind(VIEW_MAP, 0);
    if (slot >= 0) {
        ViewChosen(slot);
    }
    if (MapOn(m, e->x, e->y) && (e->code == 1 || e->code == 3)) {
        RememberMap();
        eraser = e->code == 3;
        painting = false;
        Dab(m, e->x, e->y);
        painting = true;
        return true;
    }
    I32 col = (e->x - a.x - 8) / SWATCH;
    I32 i = col + m->cols * ((e->y - top) / SWATCH_ROW);
    if (e->code == 1 && e->x >= a.x + 8 && e->y >= top && col < m->cols && i < TILES) {
        BrushPick(i);
    }
    kit_damage(a);
    return true;
}

static Bool MapChar(U32 c)
{
    if (c >= 'a' && c <= 'z') {
        c -= 32;
    }
    const U8 *digit = c > 0 && c < 128 ? strchr(hex, c) : NULL;
    if (c == 'Z') {
        UndoMap();
    } else if (digit) {
        BrushPick(digit - hex);
    } else {
        return false;
    }
    return true;
}

static Bool MapEvent(KitObject *self, const KitEvent *e)
{
    class MapView *m = (class MapView *)self;
    if (e->kind == KIT_EV_BUTTON && e->pressed) {
        return Inside(self->area, e->x, e->y) && MapPress(m, e);
    }
    if (e->kind == KIT_EV_BUTTON) {
        Bool was = painting;
        painting = false;
        Unchanged();
        return was;
    }
    if (e->kind == KIT_EV_MOTION && painting && MapOn(m, e->x, e->y)) {
        Dab(m, e->x, e->y);
        return true;
    }
    if (e->kind == KIT_EV_CHAR && MapChar(e->code)) {
        kit_damage(self->area);
        return true;
    }
    return false;
}

static const KitClassTable map_class = {KIT_OBJECT_V2, "MapView", sizeof(class MapView), &MapInit, NULL,
                                        &MapMeasure, &MapPlace, &MapDraw, &MapEvent, NULL, NULL};

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
