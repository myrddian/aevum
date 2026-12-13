/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Subtract higher windows from an upload to the single-buffered map.
// The four remaining strips are disjoint. Depth is bounded by DESK_LIMIT.
// The original stride is retained, including for a partial bottom edge.
static U0 ClipRows(I32 z, I32 x, I32 y, U32 *words, I32 stride, I32 w, I32 h)
{
    while (!failure && z < stack_size) {
        class Pane *p = &clip_gui->panes[stack_order[z++]];
        if (p->hidden) {
            continue;
        }
        I32 left = DeskClamp(p->x / 8 - x, 0, w);
        I32 right = DeskClamp((p->x + p->w) / 8 - x, 0, w);
        I32 top = DeskClamp(p->y / 16 - y, 0, h);
        I32 bottom = DeskClamp((p->y + p->h) / 16 - y, 0, h);
        if (left >= right || top >= bottom) {
            continue;
        }
        if (top) {
            ClipRows(z, x, y, words, stride, w, top);
        }
        if (bottom < h) {
            ClipRows(z, x, y + bottom, words + bottom * stride, stride, w, h - bottom);
        }
        if (left) {
            ClipRows(z, x, y + top, words + top * stride, stride, left, bottom - top);
        }
        if (right < w) {
            ClipRows(z, x + right, y + top, words + top * stride + right, stride, w - right, bottom - top);
        }
        return;
    }
    if (!failure) {
        failure = core_glyph_rows(display, x, y, words, stride, w, h);
    }
}

// Never scroll the visible map behind a window. Replay the changed
// console from its own ring through the clipper instead. The top console
// retains the ordinary incremental scroll path.
static U0 DeskGlyphs(class GuiState *g, Bool repaint)
{
    I32 top = DeskTop(g);
    U32 clear = ScreenCell(CHROME_SPACE, 0, 0, 1);
    if (repaint) {
        DeskLabels(g);
    }
    for (I32 z = 0; z < stack_size; z++) {
        I32 slot = stack_order[z];
        class Pane *p = &g->panes[slot];
        if (p->hidden) {
            continue;
        }
        if (slot != top) {
            if (!repaint && !p->title_dirty &&
                (p->kind != PANE_TEXT || ConChanged(p->console) == p->changed)) {
                continue;
            }
            clip_gui = g;
            clip_start = z + 1;
        }
        if (p->kind == PANE_TEXT) {
            TextPaneDraw(p, &g->theme, repaint || slot != top);
        } else if (repaint || p->title_dirty) {
            DeskTitle(p, &g->theme);
            if (repaint) {
                ScreenGlyphFill(p->x / 8, p->y / 16 + 1, p->w / 8, p->h / 16 - 1, clear, clear);
            }
        }
        clip_gui = NULL;
    }
}

// A desktop window keeps its full image. Neither moving it nor exposing
// a previously covered part needs an upload. All uploads precede the draft.
static Bool DeskUpload(class Pane *p)
{
    I32 dirty[4];
    I32 w = p->surface_w;
    I32 h = p->surface_h;
    CoreSurface info;
    CoreSurface s = {0, w, h, w, 8, CORE_VRAM, 0, 0};
    Bool damage = p->kind == PANE_PIXELS && ConDamageTake(p->console, dirty) == 1;
    Bool update = p->shared_dirty;
    if (!p->texture) {
        failure = core_alloc(display, CORE_VRAM, w * h, 0, &p->texture);
    }
    if (!failure && (!p->image || core_view_info(display, p->image, &info))) {
        failure = core_view(display, p->texture, &s, &p->image);
        update = true;
    }
    if (!failure && update) {
        ScreenUpload(p, 0, 0, w, h);
    } else if (!failure && damage) {
        ScreenUpload(p, dirty[0], dirty[1], dirty[2], dirty[3]);
    }
    p->shared_dirty = failure != 0;
    return update || damage;
}

// Each back page needs every changed body and the windows above it.
// Keep the wallpaper and lower windows untouched between layout changes.
static I32 DeskImages(class GuiState *g)
{
    for (I32 i = 0; i < GUI_PANES_MAX && !failure; i++) {
        if (retired[i]) {
            failure = core_release(display, retired[i]);
            if (!failure) {
                retired[i] = 0;
            }
        }
    }
    I32 first = stack_size;
    for (I32 z = 0; z < stack_size && !failure; z++) {
        class Pane *p = &g->panes[stack_order[z]];
        if (p->hidden || !p->surface) {
            continue;
        }
        if (DeskUpload(p)) {
            p->pages = GUI_RASTER_PAGES;
        }
        if (p->pages > 0) {
            p->pages--;
            if (first == stack_size) {
                first = z;
            }
        }
    }
    return first;
}

static U0 DeskBody(class Pane *p, class Theme *t)
{
    I32 top = p->y + GUI_CELL_H;
    I32 h = p->h - GUI_CELL_H;
    I32 w = p->w;
    U32 edge = p->focused && !SameColour(t, t->icon, t->body) ? t->icon : BorderColour(t);
    if (p->kind == PANE_TEXT) {
        ScreenFill(p->x, top, w, h, edge);
        ScreenFill(p->x + 1, top, w - 2, h - 1, t->body);
        return;
    }
    PixelsShown(p, &w, &h);
    if (w < p->w || h < p->h - GUI_CELL_H) {
        ScreenFill(p->x, top, p->w, p->h - GUI_CELL_H, t->body);
    }
    CoreRect rect = {0, 0, w, h};
    if (p->image && ScreenDraft()) {
        failure = draw_copy(&draft, back, p->x, top, p->image, rect, 0);
    }
}

static Bool DeskDraw(class GuiState *g)
{
    Bool force = (g->dirty & GUI_DIRTY_DESKTOP) != 0;
    if (force) {
        g->raster_pages = GUI_RASTER_PAGES;
        ScreenLayout();
        if (!strcmp(g->theme.name, "FRIENDLY")) {
            SkyPrepare();
        }
    }
    I32 first = DeskImages(g);
    Bool raster = g->raster_pages > 0;
    Bool drew = g->dirty || raster;
    if (drew) {
        ChromeDraw(&g->theme, g);
    }
    if (inspected < 0 || force) {
        DeskGlyphs(g, force);
        if (inspected >= 0) {
            InspectDraw(&g->theme);
        }
    }
    if (raster) {
        DeskBackground(&g->theme);
        LookBar(g);
        first = 0;
        g->raster_pages--;
    }
    for (I32 z = first; z < stack_size; z++) {
        class Pane *p = &g->panes[stack_order[z]];
        if (!p->hidden) {
            DeskBody(p, &g->theme);
        }
    }
    ScreenFinish(g);
    return drew || g->presented;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
