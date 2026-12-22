/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The GPU path for draw lists (draw_service.HC): a window of the shown frame with a texture, on
// DESKTOP or in a tiled frame (tile_gpu.HC, ADR 0069), has each list recorded into the frame draft,
// over its image. FILL is a draw_fill and COPY a draw_copy within the image. PIXELS and KEYED go
// through the staging ring (draw_ring.HC) and are a draw_copy or a draw_key from there. On V2 TEXT
// is drawn by the tile program, in batches (dl_text.HC). Elsewhere, and for a run the tile program
// cannot take, TEXT runs in software into the GUI's copy of the window, whose glyph cells then go
// the way of PIXELS: a cell writes every pixel it covers, so the stale copy around it does not
// matter. Every command is clipped by the list's CLIP, and they land in list order. On this path
// the GUI's copy is no longer kept, so when the texture is lost the client is sent
// GUI_EVENT_EXPOSE and redraws the whole window.
#include "../drawlist/drawlist.h"
#include "../include/software_font.h"

#include "draw_ring.HC"
#include "dl_text.HC"

#define TEXT_PREFIX (5 + 4 * DL_STYLES)

static U32 text_words[TEXT_PREFIX + GUI_DRAW_BYTES / 4];

// DrawHold: whether the frame is held for an open step, and since when.
#define DRAW_HOLD_MS 250
static Bool hold_on;
static U32 hold_since;

class GpuRun {
    class Pane *p;
    U8 *page;      // the client's writable image
    I32 clip[4];   // x0, y0, x1, y1 within the image
    I32 box[4];    // the union of what the list drew, x0, y0, x1, y1
    I32 text[4];   // glyph cells drawn into the GUI's copy, still to copy to the texture
    U8 fg[DL_STYLES];
    U8 bg[DL_STYLES];
    U32 styled;    // a bit for each style the list has set
    U32 smooth;    // and for each in the smooth font
};

// Tells the client its window must be drawn again, and starts the pane's next list from its copy.
// An expose a full queue held back is posted again each turn (SurfaceFlush), and until it is the
// pane stays off the GPU path, whose first list would show the stale copy.
static U0 DrawExpose(class Pane *p)
{
    p->draw_gpu = false;
    p->draw_open = false;
    p->draw_late = false;
    p->expose_pending = !PostOrdered(p, GUI_EVENT_EXPOSE);
}

// After a loan, or a lost draft that held a list: every window that draws with lists redraws.
static U0 DrawLost(class GuiState *g)
{
    for (I32 i = 0; i < GUI_PANES_MAX; i++) {
        class Pane *p = &g->panes[i];
        if (p->used && p->kind == PANE_SHARED && p->drawn && p->events > 0) {
            DrawExpose(p);
        }
    }
}

// v = the part of x, y, w, h inside the clip, joined to the list's box. Returns whether any is.
static Bool GpuVisible(class GpuRun *r, I32 x, I32 y, I32 w, I32 h, I32 *v)
{
    I32 *b = r->box;
    v[0] = x > r->clip[0] ? x : r->clip[0];
    v[1] = y > r->clip[1] ? y : r->clip[1];
    v[2] = x + w < r->clip[2] ? x + w : r->clip[2];
    v[3] = y + h < r->clip[3] ? y + h : r->clip[3];
    if (v[2] <= v[0] || v[3] <= v[1]) {
        return false;
    }
    if (b[2] <= b[0]) {
        memcpy(b, v, 4 * sizeof(I32));
        return true;
    }
    b[0] = v[0] < b[0] ? v[0] : b[0];
    b[1] = v[1] < b[1] ? v[1] : b[1];
    b[2] = v[2] > b[2] ? v[2] : b[2];
    b[3] = v[3] > b[3] ? v[3] : b[3];
    return true;
}

static U0 GpuTextFlush(class GpuRun *r)
{
    if (r->text[2] > r->text[0]) {
        RingStage(r->p, r->p->surface, r->text, GPU_COPY, 0);
    }
    memset(r->text, 0, sizeof(r->text));
}

// A one-command list with the run's clip and styles, drawn by the software executor. Runs that
// continue one another on the same rows are copied to the texture together.
static U0 GpuText(class GpuRun *r, U32 *c)
{
    class Pane *p = r->p;
    U32 words = c[0] >> 16;
    I32 n = 5;
    I32 tb[4];
    I32 v[4];
    DlTarget t;

    if (CompactDisplay()) {
        GpuTextFlush(r);
        if (!GpuVisible(r, c[1], c[2], DL_GLYPH_W * (I32)c[3], DL_GLYPH_H, v) || TextAdd(c, r->clip, v)) {
            return;
        }
        // In software after the batch, which it may cover.
        TextFlush();
    }

    text_words[0] = DL_CLIP | 5 << 16;
    text_words[1] = r->clip[0];
    text_words[2] = r->clip[1];
    text_words[3] = r->clip[2] > r->clip[0] ? r->clip[2] - r->clip[0] : 0;
    text_words[4] = r->clip[3] > r->clip[1] ? r->clip[3] - r->clip[1] : 0;
    for (I32 k = 0; k < DL_STYLES; k++) {
        if (r->styled & 1u << k) {
            text_words[n] = DL_STYLE | 4 << 16;
            text_words[n + 1] = k | (r->smooth & 1u << k ? DL_STYLE_SMOOTH : 0);
            text_words[n + 2] = r->fg[k];
            text_words[n + 3] = r->bg[k];
            n += 4;
        }
    }
    memcpy(text_words + n, c, words * 4);
    t.pixels = p->surface;
    t.stride = p->surface_w;
    t.height = p->surface_h;
    t.page = r->page;
    t.font = software_font();
    t.smooth = aevum_smooth_font;
    dl_draw(&t, text_words, n + words, tb);
    if (!tb[2] || !GpuVisible(r, tb[0], tb[1], tb[2], tb[3], v)) {
        return;
    }
    if (r->text[2] == v[0] && r->text[1] == v[1] && r->text[3] == v[3]) {
        r->text[2] = v[2];
        return;
    }
    GpuTextFlush(r);
    memcpy(r->text, v, sizeof(v));
}

static U0 GpuClip(class GpuRun *r, U32 *c)
{
    I32 x = c[1];
    I32 y = c[2];
    I32 right = x + (I32)c[3];
    I32 bottom = y + (I32)c[4];
    r->clip[0] = x > 0 ? x : 0;
    r->clip[1] = y > 0 ? y : 0;
    r->clip[2] = right < r->p->surface_w ? right : r->p->surface_w;
    r->clip[3] = bottom < r->p->surface_h ? bottom : r->p->surface_h;
}

static U0 GpuStep(class GpuRun *r, U32 *c)
{
    U32 op = c[0] & 0xFFFF;
    CoreView image = r->p->image;
    I32 v[4];

    if (op == DL_CLIP) {
        GpuClip(r, c);
    } else if (op == DL_STYLE) {
        // The slot is masked: the word also carries the font bit (DL_STYLE_SMOOTH).
        U32 k = c[1] & 15;
        Bool smooth = (c[1] & DL_STYLE_SMOOTH) != 0;
        r->fg[k] = c[2];
        r->bg[k] = c[3];
        r->styled |= 1u << k;
        r->smooth = smooth ? r->smooth | 1u << k : r->smooth & ~(1u << k);
        TextStyle(k, c[2], c[3], smooth);
    } else if (op == DL_TEXT) {
        GpuText(r, c);
    } else {
        GpuTextFlush(r);
        if (op == DL_COPY && GpuVisible(r, c[5], c[6], c[3], c[4], v)) {
            CoreRect from = {(I32)c[1] + v[0] - (I32)c[5], (I32)c[2] + v[1] - (I32)c[6], v[2] - v[0], v[3] - v[1]};
            I32 source[4] = {from.x, from.y, from.x + from.w, from.y + from.h};
            TextTouch(source);
            TextTouch(v);
            RingCommand(image, GPU_COPY, v[0], v[1], from, 0);
        } else if (op == DL_FILL && GpuVisible(r, c[1], c[2], c[3], c[4], v)) {
            CoreRect rect = {v[0], v[1], v[2] - v[0], v[3] - v[1]};
            TextTouch(v);
            RingCommand(image, GPU_FILL, 0, 0, rect, c[5]);
        } else if ((op == DL_PIXELS || op == DL_KEYED) && GpuVisible(r, c[1], c[2], c[3], c[4], v)) {
            TextTouch(v);
            RingStage(r->p, r->page, v, op == DL_KEYED ? GPU_KEY : GPU_COPY, c[5]);
        }
    }
}

// Records a list that dl_check accepted into the pane's texture. bounds is what it drew, x, y, w, h.
static U0 GpuList(class Pane *p, U8 *page, U32 *words, I32 count, I32 *bounds)
{
    class GpuRun r;

    memset(&r, 0, sizeof(r));
    r.p = p;
    r.page = page;
    r.clip[2] = p->surface_w;
    r.clip[3] = p->surface_h;
    list_running = true;
    TextBegin(p);
    for (I32 at = 0; at < count && !failure; at += words[at] >> 16) {
        GpuStep(&r, words + at);
    }
    GpuTextFlush(&r);
    TextFlush();
    RingDrain(p->image);
    list_running = false;
    memset(bounds, 0, 4 * sizeof(I32));
    if (r.box[2] > r.box[0]) {
        bounds[0] = r.box[0];
        bounds[1] = r.box[1];
        bounds[2] = r.box[2] - r.box[0];
        bounds[3] = r.box[3] - r.box[1];
    }
}

// Whether the pane's lists can run on the GPU: in the shown frame, DESKTOP or tiled, with its
// texture's image current, and the display not lent.
static Bool GpuReady(class GuiState *g, class Pane *p)
{
    CoreSurface info;
    return !g->lent && !g->reopen && !failure && p->frame == g->frame && p->texture &&
           p->image && !p->shared_dirty && !p->expose_pending && !core_view_info(display, p->image, &info);
}

// Draw's test for the DESKTOP frame. A tiled frame's draft must not hold lists, so they are
// submitted ahead of it.
static Bool DrawDesk(class GuiState *g)
{
    if (!ON_DESK(g) && recording && list_only) {
        GpuFlush();
    }
    return ON_DESK(g);
}

#define PICTURE_COPY -1
#define PICTURE_OPEN -2
static I32 PaneTexture(class Pane *p, Bool *made, I32 below); // pictures.HC

// Gives the pane a fresh texture for GpuStart's copy and retires the old one in retired_start,
// released once no list or frame reads it (TexturesRelease): the frame shown, and one pending,
// compose the window from the old one, and the device refuses an upload into a texture they read
// (ruling R18). False when no fresh texture can be had, or the last one replaced is not yet
// released: the pane keeps its texture untouched and this list takes the software path, as a tiled
// pane does when VRAM is short (TileTexture), so nothing is uploaded into a texture a frame reads.
static Bool GpuFresh(class Pane *p, I32 slot)
{
    CoreResource old = p->texture;
    CoreView image = p->image;
    Bool made;

    if (!old || retired_start[slot]) {
        return false;
    }
    p->texture = 0;
    p->image = 0;
    if (PaneTexture(p, &made, PICTURE_COPY) == 0) {
        retired_start[slot] = old;
        return true;
    }
    // A texture made whose view failed goes back at once: nothing has read it.
    if (p->texture && core_release(display, p->texture) == 0) {
        desk_textures--;
    }
    p->texture = old;
    p->image = image;
    return false;
}

// The pane's first list on the GPU: its texture gets the GUI's copy once, in a fresh texture
// (GpuFresh), and the patch still owed is shown with the step. False, with nothing changed, when
// there is no fresh texture: the caller runs the list in software.
static Bool GpuStart(class Pane *p)
{
    I32 merged[4];

    // Lists still to run may use the texture.
    GpuSettle();
    if (!GpuFresh(p, p - gui.panes)) {
        return false;
    }
    ScreenUpload(p, 0, 0, p->surface_w, p->surface_h);
    // The copy has no smooth text shades: the texture no longer shows the pool's pairs.
    p->smooth_pairs = 0;
    PixelsUnion(p->patch, p->draw_held, merged);
    memcpy(p->draw_held, merged, sizeof(merged));
    memset(p->patch, 0, sizeof(p->patch));
    p->draw_gpu = !failure;
    return true;
}

// The smooth text pool pairs an open window's texture may show (smooth_text.HC).
static U32 SmoothShown()
{
    U32 shown = 0;
    for (I32 i = 0; i < GUI_PANES_MAX; i++) {
        if (gui.panes[i].used) {
            shown |= gui.panes[i].smooth_pairs;
        }
    }
    return shown;
}

// Holds a list's bounds until its step ends, then has the frame compose them from the texture: on
// DESKTOP as damage, in a tiled frame as the pane's patch, which it copies (ScreenCopy). Until then
// the texture is half drawn, and DrawHold keeps the frame from composing at all. A step whose hold
// ran out (draw_late) has each list shown as it comes, until the step ends.
static U0 GpuShow(class GuiState *g, class Pane *p, Bool continues, I32 *bounds)
{
    I32 *b = p->draw_held;
    I32 merged[4];

    p->draw_open = continues;
    p->draw_late = p->draw_late && continues;
    PixelsUnion(bounds, b, merged);
    memcpy(b, merged, sizeof(merged));
    if (continues && !p->draw_late) {
        return;
    }
    if (!g->frames[p->frame].desktop) {
        PixelsUnion(b, p->patch, merged);
        memcpy(p->patch, merged, sizeof(merged));
    }
    for (I32 z = 0; z < stack_size && b[2] && !p->hidden; z++) {
        if (&g->panes[stack_order[z]] == p) {
            CoreRect area = {p->x + b[0], p->y + GUI_CELL_H + b[1], b[2], b[3]};
            CoreRect hit;
            if (Intersect(area, Bounds(p), &hit)) {
                DamageVisible(g, z + 1, hit);
            }
            break;
        }
    }
    memset(b, 0, 4 * sizeof(I32));
}

// Whether pane p holds the frame: a step open on the GPU path, whose hold has not yet run out, in
// a window of the shown frame that is shown.
static Bool DrawHolds(class GuiState *g, class Pane *p)
{
    return p->used && p->draw_open && !p->draw_late && !p->hidden && p->frame == g->frame;
}

// Whether the shown frame, DESKTOP or tiled, waits for a step still open on the GPU path. Any compose
// of that window, for its own damage or another's, a move or a theme, would read its half-drawn
// texture, so the frame draws nothing until the step's last list. A hold lasts at most DRAW_HOLD_MS:
// then the open steps are shown as they are and marked late, and a late step holds no frame again
// until it ends (its last list, the software path, an expose or a close), so a client that never
// sends its last list, or sends lists slowly, cannot stop the desktop.
static Bool DrawHold(class GuiState *g)
{
    I32 none[4] = {0, 0, 0, 0};
    Bool open = false;

    for (I32 i = 0; i < GUI_PANES_MAX; i++) {
        open = open || DrawHolds(g, &g->panes[i]);
    }
    if (!open) {
        hold_on = false;
        return false;
    }
    if (!hold_on) {
        hold_on = true;
        hold_since = TimeMs();
    }
    if (TimeMs() - hold_since < DRAW_HOLD_MS) {
        return true;
    }
    for (I32 i = 0; i < GUI_PANES_MAX; i++) {
        class Pane *p = &g->panes[i];
        if (DrawHolds(g, p)) {
            p->draw_late = true;
            GpuShow(g, p, true, none);
        }
    }
    hold_on = false;
    return false;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
