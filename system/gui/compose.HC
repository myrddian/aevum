/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

static Bool covered[GUI_PANES_MAX], patching;

// Subtract higher windows from an upload to the single-buffered map.
// The four remaining strips are disjoint. Depth is bounded by DESK_LIMIT.
// The original stride is retained, including for a partial bottom edge.
static U0 ClipRows(I32 z, I32 x, I32 y, U32 *words, I32 stride, I32 w, I32 h)
{
    // Intersect the original run with the disjoint damage first, before
    // higher windows can split it into many fragments outside the patch.
    if (patching) {
        CoreRect row = {x * 8, y * 16, w * 8, h * 16};
        patching = false;
        for (I32 i = 0; i < glyph_damage.count && !failure; i++) {
            CoreRect hit;
            if (Intersect(row, glyph_damage.area[i], &hit)) {
                I32 left = hit.x / 8;
                I32 top = hit.y / 16;
                U32 *src = words + (top - y) * stride + left - x;
                ClipRows(z, left, top, src, stride, hit.w / 8, hit.h / 16);
            }
        }
        patching = true;
        return;
    }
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
        DisplayRows(x, y, words, stride, w, h);
    }
}

// A clipped replay of a retained ring must not scroll or fill outside
// the patch. Normal console changes still reach all visible rows.
static Bool Touches(class GuiState *g, I32 z, CoreRect r)
{
    CoreRect hit;
    for (I32 i = 0; i < glyph_damage.count; i++) {
        if (Intersect(glyph_damage.area[i], r, &hit) && (z + 1 == stack_size || Repair(g, stack_size - 1, hit, z))) {
            return true;
        }
    }
    return false;
}

static U0 ClearExposed(class GuiState *g)
{
    U32 clear = ScreenCell(CHROME_SPACE, 0, 0, 1);
    Bool labels = false;
    I32 top = DeskTop(g);
    for (I32 i = 0; i < glyph_damage.count; i++) {
        CoreRect r = glyph_damage.area[i];
        // The top terminal will overwrite its title and every body cell.
        CoreRect hit;
        if (top >= 0 && !g->panes[top].inset && g->panes[top].kind == PANE_TEXT &&
            Intersect(r, Bounds(&g->panes[top]), &hit) && hit.w == r.w && hit.h == r.h) {
            continue;
        }
        ScreenGlyphFill(r.x / 8, r.y / 16, r.w / 8, r.h / 16, clear, clear);
        labels = labels || r.x < 200;
    }
    if (labels) {
        clip_gui = g;
        clip_start = 0;
        patching = true;
        DeskLabels(g);
        patching = false;
        clip_gui = NULL;
    }
}

static U0 DeskGlyphs(class GuiState *g, Bool repaint)
{
    I32 top = DeskTop(g);
    if (repaint) {
        clip_gui = g;
        clip_start = 0;
        DeskLabels(g);
        clip_gui = NULL;
    } else if (glyph_damage.count) {
        ClearExposed(g);
    }
    // Lower panes already clip to every window above them. Repair
    // the front window first, even when another console is scrolling.
    for (I32 z = stack_size - 1; z >= 0; z--) {
        I32 slot = stack_order[z];
        class Pane *p = &g->panes[slot];
        if (p->hidden || covered[slot]) {
            continue;
        }
        // Keep the covered windows and their pending text intact while
        // moving the outline. Apply changes on the release repaint.
        if (preview && slot != top && !repaint && !glyph_damage.count && !p->title_dirty) {
            continue;
        }
        Bool exposed = glyph_damage.count && ((slot == top && p->title_dirty) || Touches(g, z, Bounds(p)));
        Bool text = p->kind == PANE_TEXT;
        // While the top window moves, expose the last complete rows of
        // lower consoles. Keep their stamps so the next stationary pass
        // picks up every intervening write, including a ring rotation.
        Bool retained = held_window == top && slot != top && !repaint && glyph_damage.count &&
                        text && p->cells && p->inks == pane_inks && !p->title_dirty && !p->scroll;
        Bool changed = text && !retained && (p->title_dirty || p->inks != pane_inks ||
                                             ConChanged(p->console) != p->changed);
        if (!repaint && !exposed && !changed && !p->title_dirty) {
            continue;
        }
        if (visible) {
            DragRestore(false);
        }
        patching = exposed && !changed && !p->title_dirty;
        if (slot != top || patching) {
            clip_gui = g;
            clip_start = z + 1;
        }
        if (retained) {
            DeskTitle(p, &g->theme);
            ReplayRows(p);
        } else if (text) {
            TextPaneDraw(p, &g->theme, repaint || exposed);
        } else {
            DeskTitle(p, &g->theme);
        }
        clip_gui = NULL;
        patching = false;
    }
    glyph_damage.count = 0;
}

// A desktop window keeps its full image. Neither moving it nor exposing
// a previously covered part needs an upload. Upload each image before
// recording any command that uses it, including a packed patch copy.
static U0 DeskUpload(class GuiState *g, class Pane *p, I32 z)
{
    I32 dirty[4];
    I32 w = p->surface_w;
    I32 h = p->surface_h;
    CoreSurface info;
    CoreSurface s = {0, w, h, w, 8, CORE_VRAM, 0, 0};
    Bool damage = p->kind == PANE_PIXELS && ConDamageTake(p->console, dirty) == 1;
    Bool update = p->shared_dirty;
    if (p->kind == PANE_SHARED && p->patch[2]) {
        memcpy(dirty, p->patch, sizeof(dirty));
        damage = true;
    }
    if (p->image && !update && !damage && !(g->dirty & GUI_DIRTY_DESKTOP) && !glyph_damage.count) {
        return;
    }
    if (!p->texture) {
        failure = core_alloc(display, CORE_VRAM, w * h, 0, &p->texture);
    }
    if (!failure && (!p->image || core_view_info(display, p->image, &info))) {
        failure = core_view(display, p->texture, &s, &p->image);
        update = true;
    }
    if (!failure && update) {
        dirty[0] = 0;
        dirty[1] = 0;
        dirty[2] = w;
        dirty[3] = h;
    }
    if (!failure && (update || damage)) {
        if (!update && p->kind == PANE_SHARED && p->patch_part_count > 1 &&
            p->patch_part_count <= GUI_PATCH_PARTS) {
            ScreenUploadParts(p, p->patch_parts, p->patch_part_count);
        } else {
            ScreenUpload(p, dirty[0], dirty[1], dirty[2], dirty[3]);
        }
        CoreRect area = {p->x + dirty[0], p->y + 16 + dirty[1], dirty[2], dirty[3]};
        CoreRect hit;
        if (Intersect(area, Bounds(p), &hit)) {
            DamageVisible(g, z + 1, hit);
        }
    }
    p->shared_dirty = failure != 0;
    memset(p->patch, 0, sizeof(p->patch));
    p->patch_part_count = 0;
}

static U0 DeskImages(class GuiState *g)
{
    for (I32 i = 0; i < GUI_PANES_MAX && !failure; i++) {
        if (retired[i]) {
            failure = core_release(display, retired[i]);
            if (!failure) {
                retired[i] = 0;
            }
        }
    }
    for (I32 z = 0; z < stack_size && !failure; z++) {
        I32 slot = stack_order[z];
        class Pane *p = &g->panes[slot];
        if (p->hidden) {
            continue;
        }
        if (glyph_damage.count || (g->dirty & GUI_DIRTY_DESKTOP)) {
            covered[slot] = !Repair(g, stack_size - 1, Bounds(p), z);
        }
        // Keep the last complete pixel image during a rubber-band drag.
        // Do not consume pending damage until the image can be refreshed.
        if (preview && p->image && !glyph_damage.count && !(g->dirty & GUI_DIRTY_DESKTOP)) {
            continue;
        }
        if (!covered[slot] && p->surface) {
            DeskUpload(g, p, z);
        }
    }
}

// Raster-only client damage can share the text pass and its per-page
// repair. Round out to complete cells so a fallback row is replayed too.
static U0 LimitRaster(class GuiState *g)
{
    class Damage *d = &pages[draw_page];
    if (!CompactDisplay() || !d->count || g->raster_pages || glyph_damage.count ||
        (g->dirty & ~GUI_DIRTY_WHO) || held_window >= 0) {
        return;
    }
    for (I32 i = 0; i < d->count; i++) {
        CoreRect r = d->area[i];
        r.w = (r.w + (r.x & 7) + 7) & ~7;
        r.h = (r.h + (r.y & 15) + 15) & ~15;
        r.x &= ~7;
        r.y &= ~15;
        IncludeArea(&raster_patch, r);
    }
}

static Bool DeskDraw(class GuiState *g)
{
    if (glyph_damage.count > DAMAGE_MAX) {
        DeskDirty(g);
    }
    Bool was_captured = captured;
    DragCapture(g);
    DeskImages(g);
    if (pages[0].count > DAMAGE_MAX || pages[1].count > DAMAGE_MAX) {
        DeskDirty(g);
    }
    Bool force = (g->dirty & GUI_DIRTY_DESKTOP) != 0;
    if (force) {
        g->raster_pages = CompactDisplay() ? 1 : GUI_RASTER_PAGES;
        glyph_damage.count = 0;
        pages[0].count = 0;
        pages[1].count = 0;
        ScreenLayout();
        RailPrepare();
        if (!strcmp(g->theme.name, "FRIENDLY")) {
            SkyPrepare();
        }
    }
    Bool drew = g->dirty || g->raster_pages || glyph_damage.count;
    LimitRaster(g);
    if (g->dirty || g->raster_pages) {
        ChromeDraw(&g->theme, g);
    }
    RepairPage(g);
    g->presented = false;
    if (!CompactDisplay()) {
        ScreenSubmit();
        // Finish live text resizes before repainting the glyph plane. Even
        // if the release ended the drag this frame, the console gets its event.
        if (live_console >= 0) {
            class Pane *p = &g->panes[live_console];
            if (p->used && p->resize_deferred && p->columns) {
                PaneConsoleResize(p, live_console);
            }
            live_console = -1;
        }
        // Keep the old text and preview until the matching raster is ready.
        if (force || glyph_damage.count) {
            ScreenPublish(g);
        }
    }
    if (force || glyph_damage.count || !preview || shown.x * 8 != target.x ||
        shown.y * 16 != target.y || shown.w * 8 != target.w || shown.h * 16 != target.h) {
        DragRestore(force);
    }
    if (inspected < 0 || force || glyph_damage.count) {
        DeskGlyphs(g, force);
        if (inspected >= 0) {
            InspectDraw(&g->theme);
        }
    }
    DragPaint(&g->theme);
    ObjectTag(g);
    if (CompactDisplay()) {
        ScreenFinish(g);
    } else {
        ScreenPublish(g);
        ScreenRecover(g);
    }
    DragPublished(g, was_captured);
    if (g->presented && !CompactDisplay()) {
        draw_page ^= 1;
    }
    return drew || g->presented;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
