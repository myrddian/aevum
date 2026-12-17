/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The Sprites, Tiles and Music documents, an ArtView each, whose command is the document's
// ViewKey. An Import... button, 8 pixels in from the top left, opens the file dialog on /WORK for
// the document, and Music has Clear beside it. Under them, from 40 pixels down, a line describes
// the document and from 64 down the art shows: a bank's frames, 64 pixels square and 72 apart, or
// the 16 tiles, 32 pixels square in 36 pixel frames 40 apart, of which a click selects the first
// that a tile import fills.
#define ART_TOP 40
#define ART_FRAME 64
#define ART_TILE 40
#define ART_TILE_ROW 56

class ArtView {
    KitObject base;
    KitObject *import, *clear;
};

static I32 ArtKind(KitObject *self)
{
    return self->command / 4;
}

static U0 ArtClicked(KitObject *button, U32 what, I32 command, U0 *owner)
{
    KitObject *self = owner;
    I32 kind = ArtKind(self);
    I32 slot = ViewFind(kind, self->command % 4);
    if (what != KIT_CLICKED) {
        return;
    }
    if (slot >= 0) {
        ViewChosen(slot);
    }
    if (command) {
        Import(3, NULL);
        StatusShow(notice);
    } else if (kind == VIEW_SPRITES) {
        AskImport(1, "Import Sprite");
    } else if (kind == VIEW_TILES) {
        AskImport(0, "Import Tiles");
    } else {
        AskImport(2, "Import Music");
    }
}

static KitObject *ArtButton(KitObject *self, const U8 *text, I32 command)
{
    KitValue v;
    KitObject *button = kit_create("Button", &ArtClicked, self, command);
    v.type = KIT_VALUE_TEXT;
    v.text = text;
    kit_set(button, KIT_PROP_TEXT, &v);
    return button;
}

static U0 ArtInit(KitObject *self)
{
    class ArtView *v = (class ArtView *)self;
    v->import = ArtButton(self, "Import...", 0);
    if (ArtKind(self) == VIEW_MUSIC) {
        v->clear = ArtButton(self, "Clear", 1);
    }
}

static U0 ArtDestroy(KitObject *self)
{
    kit_destroy(((class ArtView *)self)->import);
    kit_destroy(((class ArtView *)self)->clear);
}

static U0 ArtMeasure(KitObject *self, KitSize *wanted)
{
    wanted->w = 16 + 4 * ART_TILE;
    wanted->h = ART_TOP + 24 + ART_FRAME;
}

static U0 ArtPlace(KitObject *self, KitRect area)
{
    class ArtView *v = (class ArtView *)self;
    KitRect at;
    at.x = area.x + 8;
    at.y = area.y + 8;
    at.w = 96;
    at.h = 24;
    kit_place(v->import, at);
    at.x += 104;
    at.w = 72;
    kit_place(v->clear, at);
}

// How many tiles fit in a row of the view.
static I32 ArtColumns(KitObject *self)
{
    I32 cols = (self->area.w - 16) / ART_TILE;
    return cols < 1 ? 1 : cols > TILES ? TILES : cols;
}

// "S x S, N frames", or "N frame" for one.
static U0 ArtSprites(KitCanvas *canvas, KitObject *self, I32 x, I32 y)
{
    U8 text[32];
    Art *a = &world.art[self->command % 4];
    I32 n = Decimal(a->side, text);
    strcpy(text + n, " x ");
    n += 3 + Decimal(a->side, text + n + 3);
    strcpy(text + n, ", ");
    n += 2 + Decimal(a->frames, text + n + 2);
    strcpy(text + n, a->frames == 1 ? " frame" : " frames");
    kit_text(canvas, x, y, text, KIT_ROLE_PANE_INK, KIT_ROLE_PANE);
    for (I32 f = 0; f < a->frames; f++) {
        I32 fx = x + f * (ART_FRAME + 8);
        Preview(canvas, a->pixels[f], a->side, fx, y + 24, ART_FRAME / a->side);
        Outline(canvas, fx - 1, y + 23, ART_FRAME + 2, ART_FRAME + 2, KIT_ROLE_DARK);
    }
}

static U0 ArtTiles(KitCanvas *canvas, KitObject *self, I32 x, I32 y)
{
    U8 text[] = "Imports start at tile 0";
    U8 label[] = "0";
    I32 cols = ArtColumns(self);
    text[22] = hex[brush];
    kit_text(canvas, x, y, text, KIT_ROLE_PANE_INK, KIT_ROLE_PANE);
    for (I32 i = 0; i < TILES; i++) {
        I32 tx = x + ART_TILE * (i % cols);
        I32 ty = y + 24 + ART_TILE_ROW * (i / cols);
        U8 role = i == brush ? KIT_ROLE_ACCENT : KIT_ROLE_DARK;
        Preview(canvas, world.tiles[i], 8, tx + 2, ty + 2, 4);
        Outline(canvas, tx, ty, 36, 36, role);
        label[0] = hex[i];
        kit_text(canvas, tx + 14, ty + 37, label, i == brush ? KIT_ROLE_ACCENT : KIT_ROLE_PANE_INK,
                 KIT_ROLE_PANE);
    }
}

// "Score: B BPM, N bars", or "No score".
static U0 ArtMusic(KitCanvas *canvas, I32 x, I32 y)
{
    U8 text[40];
    if (!world.song.magic) {
        kit_text(canvas, x, y, "No score", KIT_ROLE_PANE_INK, KIT_ROLE_PANE);
        return;
    }
    strcpy(text, "Score: ");
    I32 n = 7 + Decimal(world.song.bpm, text + 7);
    strcpy(text + n, " BPM, ");
    n += 6 + Decimal(world.song.bars, text + n + 6);
    strcpy(text + n, world.song.bars == 1 ? " bar" : " bars");
    kit_text(canvas, x, y, text, KIT_ROLE_PANE_INK, KIT_ROLE_PANE);
}

static U0 ArtDraw(KitObject *self, KitCanvas *canvas)
{
    class ArtView *v = (class ArtView *)self;
    KitRect a = self->area;
    I32 kind = ArtKind(self);
    kit_fill(canvas, a, KIT_ROLE_PANE);
    kit_draw(v->import, canvas);
    kit_draw(v->clear, canvas);
    if (kind == VIEW_SPRITES) {
        ArtSprites(canvas, self, a.x + 8, a.y + ART_TOP);
    } else if (kind == VIEW_TILES) {
        ArtTiles(canvas, self, a.x + 8, a.y + ART_TOP);
    } else {
        ArtMusic(canvas, a.x + 8, a.y + ART_TOP);
    }
}

// A press in Tiles on a tile selects it.
static U0 ArtPress(KitObject *self, I32 x, I32 y)
{
    I32 left = self->area.x + 8;
    I32 top = self->area.y + ART_TOP + 24;
    I32 cols = ArtColumns(self);
    I32 col = (x - left) / ART_TILE;
    I32 i = col + cols * ((y - top) / ART_TILE_ROW);
    I32 slot = ViewFind(ArtKind(self), self->command % 4);
    if (slot >= 0) {
        ViewChosen(slot);
    }
    if (ArtKind(self) == VIEW_TILES && x >= left && y >= top && col < cols && i < TILES) {
        BrushPick(i);
    }
}

static Bool ArtEvent(KitObject *self, const KitEvent *e)
{
    class ArtView *v = (class ArtView *)self;
    KitRect a = self->area;
    Bool used = kit_event(v->import, e) | kit_event(v->clear, e);
    if (e->kind == KIT_EV_BUTTON && e->pressed && Inside(a, e->x, e->y)) {
        ArtPress(self, e->x, e->y);
        kit_damage(a);
        return true;
    }
    return used;
}

static const KitClassTable art_class = {KIT_OBJECT_V1, "ArtView", sizeof(class ArtView), &ArtInit, &ArtDestroy,
                                        &ArtMeasure, &ArtPlace, &ArtDraw, &ArtEvent, NULL, NULL};

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
