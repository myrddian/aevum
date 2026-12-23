/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Client text leaves the side columns and bottom row for the frame.
static U0 PatchFill(CoreRect clip, I32 x, I32 y, I32 w, I32 h, U32 colour)
{
    CoreRect a = {x, y, w, h};
    CoreRect hit;
    if (Intersect(clip, a, &hit)) {
        ScreenFill(hit.x, hit.y, hit.w, hit.h, colour);
    }
}

// Only repair the exposed part of the two pieces of the title strip.
// Keep the last four 24-pixel controls aligned with DeskPress.
static U0 ArtTitle(CoreRect clip, I32 x, I32 y, I32 width, I32 sx, I32 sy)
{
    CoreRect plate = {x, y, width, 16};
    CoreRect hit;
    if (Intersect(clip, plate, &hit) && ScreenDraft()) {
        CoreRect src = {sx + hit.x - x, sy + hit.y - y, hit.w, hit.h};
        failure = draw_copy(&draft, back, hit.x, hit.y, art, src, 0);
    }
}

static U0 RepairBody(class Pane *p, class Theme *t, CoreRect clip)
{
    I32 x = p->x;
    I32 y = p->y + 16;
    I32 w = p->w;
    I32 h = p->h - 16;
    if (p->inset) {
        // The console still makes its outer cells transparent on default ink.
        PatchFill(clip, x + 8, y, w - 16, h - 16, t->body);
    }
    if (Workstation(t)) {
        I32 sy = p->focused ? 0 : 16;
        ArtTitle(clip, x, p->y, w - 96, 0, sy);
        ArtTitle(clip, x + w - 96, p->y, 96, GUI_WIDTH - 96, sy);
        if (p->kind == PANE_TEXT) {
            U32 face = p->focused ? 75 : 68;
            PatchFill(clip, x, y, 8, h, face);
            PatchFill(clip, x + w - 8, y, 8, h, face);
            PatchFill(clip, x, y + h - 16, w, 16, face);
            PatchFill(clip, x, y, 1, h, 70);
            PatchFill(clip, x + w - 1, y, 1, h, 65);
            PatchFill(clip, x, y + h - 1, w, 1, 65);
            PatchFill(clip, x + 7, y, 1, h - 16, 66);
            PatchFill(clip, x + w - 8, y, 1, h - 16, 70);
            PatchFill(clip, x + 7, y + h - 16, w - 14, 1, 70);
            return;
        }
    }
    if (p->kind == PANE_TEXT) {
        U32 edge = p->focused && !SameColour(t, t->icon, t->body) ? t->icon : BorderColour(t);
        PatchFill(clip, x, y, 8, h - 16, t->body);
        PatchFill(clip, x + w - 8, y, 8, h - 16, t->body);
        PatchFill(clip, x, y + h - 16, w, 16, t->body);
        PatchFill(clip, x, y, 1, h, edge);
        PatchFill(clip, x + w - 1, y, 1, h, edge);
        PatchFill(clip, x + 1, y + h - 1, w - 2, 1, edge);
        return;
    }
    PixelsShown(p, &w, &h);
    CoreRect image = {x, y, w, h};
    CoreRect src;
    if (p->image && Intersect(clip, image, &src) && ScreenDraft()) {
        src.x -= x;
        src.y -= y;
        failure = draw_copy(&draft, back, x + src.x, y + src.y, p->image, src, 0);
    } else if (!p->image) {
        PatchFill(clip, x, y, w, h, t->body); // starved (pictures.HC)
    }
    PatchFill(clip, x + w, y, p->w - w, h, t->body);
    PatchFill(clip, x, y + h, p->w, p->h - h - 16, t->body);
}

// The first 96 pixels include every icon and shadow. Cache them after
// a full repaint, before the windows can cover the launcher strip.
#define RAIL_WIDTH 96
static CoreResource rail_pixels;
static CoreView rail;

static U0 RailPrepare()
{
    CoreSurface s = {0, RAIL_WIDTH, SKY_ROWS, RAIL_WIDTH, 8, CORE_VRAM, 0, 0};
    if (!failure && (!rail || core_view_info(display, rail, &s))) {
        failure = core_view(display, rail_pixels, &s, &rail);
    }
}

static U0 RepairBackground(class Theme *t, CoreRect r)
{
    if (r.x < RAIL_WIDTH && ScreenDraft()) {
        I32 w = r.x + r.w > RAIL_WIDTH ? RAIL_WIDTH - r.x : r.w;
        CoreRect src = {r.x, r.y - 16, w, r.h};
        failure = draw_copy(&draft, back, r.x, r.y, rail, src, 0);
        r.x += w;
        r.w -= w;
    }
    if (r.w > 0 && ScreenDraft()) {
        if (!strcmp(t->name, "FRIENDLY")) {
            CoreRect src = {r.x, r.y - 16, r.w, r.h};
            SkyCopy(src);
        } else {
            ScreenFill(r.x, r.y, r.w, r.h, t->desktop);
        }
    }
}

// Walk from front to back. Each visible piece belongs to exactly one
// owner. A nonnegative stop asks whether that layer has any visible pixels.
static Bool Repair(class GuiState *g, I32 z, CoreRect area, I32 stop)
{
    while (z > stop && !failure) {
        class Pane *p = &g->panes[stack_order[z--]];
        CoreRect hit;
        if (!p->hidden && Intersect(area, Bounds(p), &hit)) {
            if (stop < 0) {
                RepairBody(p, &g->theme, hit);
            }
            if (hit.w == area.w && hit.h == area.h) {
                return false;
            }
            CoreRect rest[4];
            I32 n = Outside(area, hit, rest);
            for (I32 i = 0; i < n; i++) {
                if (Repair(g, z, rest[i], stop) && stop >= 0) {
                    return true;
                }
            }
            return false;
        }
    }
    if (stop < 0) {
        RepairBackground(&g->theme, area);
    }
    return true;
}

// Pixels arriving behind a window must never invalidate its covering
// title, body or borders. Save visible fragments for each page separately.
// A window whose snapshot is dragged covers nothing where it was (DragCapture).
static U0 DamageVisible(class GuiState *g, I32 z, CoreRect r)
{
    while (z < stack_size) {
        I32 slot = stack_order[z++];
        class Pane *p = &g->panes[slot];
        CoreRect hit;
        if (!p->hidden && !(captured && slot == held_window) && Intersect(r, Bounds(p), &hit)) {
            CoreRect rest[4];
            I32 n = Outside(r, hit, rest);
            for (I32 i = 0; i < n; i++) {
                DamageVisible(g, z, rest[i]);
            }
            return;
        }
    }
    RasterDamage(r);
}

static U0 RepairPage(class GuiState *g)
{
    class Damage *d = &pages[draw_page];
    if (g->raster_pages) {
        DeskBackground(&g->theme);
        CoreRect strip = {0, 16, RAIL_WIDTH, SKY_ROWS};
        if ((CompactDisplay() || g->raster_pages == 2) && ScreenDraft()) {
            failure = draw_copy(&draft, rail, 0, 0, back, strip, 0);
        }
        LookBar(g);
        for (I32 z = 0; z < stack_size; z++) {
            class Pane *p = &g->panes[stack_order[z]];
            if (!p->hidden && Repair(g, stack_size - 1, Bounds(p), z)) {
                RepairBody(p, &g->theme, Bounds(p));
            }
        }
        g->raster_pages--;
    } else {
        for (I32 i = 0; i < d->count; i++) {
            Repair(g, stack_size - 1, d->area[i], -1);
        }
    }
    d->count = 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
