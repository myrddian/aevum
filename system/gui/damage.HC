/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// One glyph map and two independent raster pages. Keep disjoint rectangles
// in screen coordinates. A fragmented batch falls back to a full refresh.
#define DAMAGE_MAX 24
class Damage {
    I32 count;
    CoreRect area[DAMAGE_MAX];
};

static class Damage glyph_damage, pages[2];
static I32 draw_page;

static CoreRect Bounds(class Pane *p)
{
    CoreRect r = {p->x, p->y, p->w, p->h};
    return r;
}

static Bool Intersect(CoreRect a, CoreRect b, CoreRect *out)
{
    I32 right = a.x + a.w < b.x + b.w ? a.x + a.w : b.x + b.w;
    I32 bottom = a.y + a.h < b.y + b.h ? a.y + a.h : b.y + b.h;
    out->x = a.x > b.x ? a.x : b.x;
    out->y = a.y > b.y ? a.y : b.y;
    out->w = right - out->x;
    out->h = bottom - out->y;
    return out->w > 0 && out->h > 0;
}

// Remove an intersection. Keep the side strips between the other two.
static I32 Outside(CoreRect a, CoreRect cut, CoreRect *part)
{
    I32 n = 0;
    if (a.y < cut.y) {
        part[n] = a;
        part[n++].h = cut.y - a.y;
    }
    if (cut.y + cut.h < a.y + a.h) {
        part[n] = a;
        part[n].y = cut.y + cut.h;
        part[n].h = a.y + a.h - part[n].y;
        n++;
    }
    if (a.x < cut.x) {
        part[n] = cut;
        part[n].x = a.x;
        part[n++].w = cut.x - a.x;
    }
    if (cut.x + cut.w < a.x + a.w) {
        part[n] = cut;
        part[n].x = cut.x + cut.w;
        part[n].w = a.x + a.w - part[n].x;
        n++;
    }
    return n;
}

// Subtract only the entries present at the beginning of this insertion.
// New fragments of the same rectangle are disjoint by construction.
static U0 Insert(class Damage *d, CoreRect r, I32 until)
{
    while (until > 0) {
        CoreRect hit;
        if (Intersect(r, d->area[--until], &hit)) {
            CoreRect rest[4];
            I32 n = Outside(r, hit, rest);
            for (I32 i = 0; i < n; i++) {
                Insert(d, rest[i], until);
            }
            return;
        }
    }
    if (d->count < DAMAGE_MAX) {
        d->area[d->count++] = r;
    } else {
        d->count = DAMAGE_MAX + 1;
    }
}

static U0 Mark(class Damage *d, CoreRect r)
{
    if (d->count <= DAMAGE_MAX && r.w > 0 && r.h > 0) {
        Insert(d, r, d->count);
    }
}

static U0 RasterDamage(CoreRect r)
{
    Mark(&pages[0], r);
    // Compact has one retained painting. The compositor propagates
    // its changes to both output pages independently.
    if (!CompactDisplay()) {
        Mark(&pages[1], r);
    }
}

static U0 LayoutDamage(CoreRect r)
{
    Mark(&glyph_damage, r);
    RasterDamage(r);
}

static U0 WindowDamage(class GuiState *g, class Pane *p)
{
    if (p->frame == g->frame && !p->hidden) {
        LayoutDamage(Bounds(p));
    }
    g->dirty |= GUI_DIRTY_DOC;
}

// Insert the destination first, then only the vacated part of the source.
static U0 DeskMove(class Pane *p, I32 slot, I32 x, I32 y, I32 w, I32 h)
{
    CoreRect old = Bounds(p);
    Bool cached = !p->title_dirty && w == old.w && h == old.h && p->kind == PANE_TEXT && !p->inset;
    PaneMove(p, slot, x, y, w, h);
    if (cached) {
        p->title_dirty = false; // moving the whole window reuses its saved title
    }
    LayoutDamage(Bounds(p));
    if (x != old.x || y != old.y || w < old.w || h < old.h) {
        LayoutDamage(old);
    }
}

static U0 DeskFocus(class GuiState *g, I32 slot)
{
    if (slot < 0) {
        return;
    }
    class Pane *p = &g->panes[slot];
    if (p->used && !p->hidden && p->frame == g->frame && Workstation(&g->theme)) {
        RasterDamage(Bounds(p));
        return;
    }
    if (p->used && !p->hidden && p->frame == g->frame && p->kind == PANE_TEXT) {
        CoreRect edge = {p->x, p->y + 16, 1, p->h - 16};
        RasterDamage(edge);
        edge.x += p->w - 1;
        RasterDamage(edge);
        edge.x = p->x + 1;
        edge.y = p->y + p->h - 1;
        edge.w = p->w - 2;
        edge.h = 1;
        RasterDamage(edge);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
