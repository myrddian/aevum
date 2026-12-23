/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// GUI_DRAW (gui.v1 type 17, spec/abi/libgui-v1.md): a GuiDraw names the sender's window by its image
// handle, its writable image by offset, and a range of drawlist commands in the window's command
// allocation. The first list binds that allocation to the pane, which maps it until the pane ends.
// It must be no window, launch record or clipboard item. The client can still write it, so the GUI
// copies the list into draw_words and reads only the copy. On V2 a window of the shown frame with a
// texture, on DESKTOP or in a tiled frame (ADR 0069), runs it on the GPU path (draw_gpu.HC).
// Otherwise it takes the software path: the list runs into
// the GUI's copy of the window, and its bounds join the patch the next frame uploads. The lists of
// a step that continues hold their bounds in draw_held until the last one. A window without images
// (GUI_OPEN_DRAWABLE) has its commands in its own range, names no writable image and has only the GPU
// path (DrawableRun). A window's first list that runs is logged as "GUI lists <slot>".
#include "../drawlist/drawlist.h"
#include "../include/software_font.h"
#include "../../build/font8x16_smooth.h"

static U32 draw_words[GUI_DRAW_BYTES / 4];

// Binds the window's command allocation at its first list, then accepts only that handle: 0, or
// KERR_INVALID for a handle that is malformed or not the bound one. A handle another window has
// bound, or one the GUI cannot map now, is KERR_BUSY: the client keeps its step and tries again.
static I32 DrawBind(class GuiState *g, class Pane *p, I32 handle)
{
    if (p->draw_handle) {
        return handle == p->draw_handle ? 0 : KERR_INVALID;
    }
    if (p->drawable) {
        if (handle != p->shared_id) {
            return KERR_INVALID;
        }
        p->draw_handle = handle;
        p->draw_base = p->shared_base;
#ifdef GUI_V2
        draw_hidden[p - g->panes] = false;
#endif
        return 0;
    }
    if (handle <= 0 || handle == clipboard.handle) {
        return KERR_INVALID;
    }
    for (I32 i = 0; i < GUI_PANES_MAX; i++) {
        class Pane *q = &g->panes[i];
        if (q->used && (q->shared_id == handle || q->control == handle)) {
            return KERR_INVALID;
        }
        if (q->used && q->draw_handle == handle) {
            return KERR_BUSY;
        }
    }
    p->draw_base = ShareMap(handle, GUI_DRAW_BYTES);
    if (p->draw_base == NULL) {
        return KERR_BUSY;
    }
    p->draw_handle = handle;
#ifdef GUI_V2
    draw_hidden[p - g->panes] = false; // the slot's last window may have left it set
#endif
    return 0;
}

// Copies the list out of the shared range once: 0, or the refusal (DrawBind) or KERR_INVALID for a
// range outside it.
static I32 DrawCopy(class GuiState *g, class Pane *p, KSharedRange *list)
{
    U32 first = p->drawable ? GUI_DRAWABLE_LIST : 0; // where the command allocation begins
    U32 end = first + GUI_DRAW_BYTES;
    I32 bound;

    if (list->offset < first || list->offset > end || list->size > end - list->offset || list->size & 3) {
        return KERR_INVALID;
    }
    bound = DrawBind(g, p, list->handle);
    if (bound != 0) {
        return bound;
    }
    memcpy(draw_words, p->draw_base + list->offset, list->size);
    return 0;
}

#ifdef GUI_V2

// The windows of the frame now shown whose lists were skipped while it was hidden draw again whole
// (DrawExpose), on the GPU path now that their frame shows. A window that has bound no list is not
// one of them, whatever its slot last held, and a starved one waits for its picture (PicturesReturn).
// FrameSwitch calls it.
static U0 DrawShown(class GuiState *g)
{
    for (I32 i = 0; i < GUI_PANES_MAX; i++) {
        class Pane *p = &g->panes[i];
        if (draw_hidden[i] && p->used && p->kind == PANE_SHARED && p->draw_handle && p->frame == g->frame &&
            !p->starved) {
            draw_hidden[i] = false;
            DrawExpose(p);
        }
    }
}

// Whether the pane, of the shown frame, has a stale copy and no live view of its picture, as after a loan:
// the frame that makes the view, once the window shows, fills the picture and has the client draw it all
// again (PictureFill), so its lists until then are not worth running. A tile without a texture is drawn
// in software for good.
static Bool ViewLost(class GuiState *g, class Pane *p)
{
    CoreSurface info;

    return p->copy_stale && (ON_DESK(g) || p->texture) && (!p->image || core_view_info(display, p->image, &info));
}

// A window in a hidden frame, or any while the screen is lent, skips its lists, which the GUI's copy
// would otherwise draw in software, smooth text a pixel at a time, often whole windows after a loan
// or at boot, and while a full-screen program wants the CPU: its frame's return (DrawShown), or the
// screen's (DrawLost), has it draw again. A starved window skips them until its picture is back
// (pictures.HC), as does one whose picture a loan lost, until it shows (ViewLost). A step left open ends
// here, and holds no frame. Returns 0, or KERR_INVALID for a list that fails its check.
static I32 DrawSkip(class GuiState *g, class Pane *p, DlTarget *t, GuiDraw *req)
{
    if (dl_check(t, draw_words, req->list.size / 4) != 0) {
        return KERR_INVALID;
    }
    draw_hidden[p - g->panes] = p->frame != g->frame || p->starved;
    p->draw_gpu = false;
    p->draw_open = false;
    p->draw_late = false;
    memset(p->draw_held, 0, sizeof(p->draw_held));
    p->copy_stale = true;
    p->drawn = true;
    p->close_asked = false;
    return 0;
}

// The GPU path, begun by GpuStart: the list goes into the texture, and a list the device lost has
// the client redraw.
static U0 DrawGpu(class GuiState *g, class Pane *p, GuiDraw *req, U8 *page)
{
    I32 bounds[4];

    p->copy_stale = true;
    GpuList(p, page, draw_words, req->list.size / 4, bounds);
    if (failure) {
        DrawExpose(p);
    }
    GpuShow(g, p, (req->flags & GUI_DRAW_CONTINUES) != 0, bounds);
}

// Runs the copied list in a window without images. Its first list since it opened or changed size makes
// its texture, unless a frame has, and draws over the theme's plain body. When there is no room, or no
// live view, the list is skipped: the frame that sees to that asks the client to draw again (PictureFill).
static I32 DrawableRun(class GuiState *g, class Pane *p, DlTarget *t, GuiDraw *req)
{
    CoreRect whole = {0, 0, p->surface_w, p->surface_h};
    Bool made = false;

    if (dl_check(t, draw_words, req->list.size / 4) != 0) {
        return KERR_INVALID;
    }
    if ((!p->drawn && (failure || PaneTexture(p, &made, PICTURE_UNSEEN) != 0)) || !GpuReady(g, p) ||
        !(p->draw_gpu || GpuStart(p))) {
        p->shared_dirty = p->shared_dirty || made; // it is still to be filled
        return DrawSkip(g, p, t, req);
    }
    if (made) {
        p->smooth_pairs = 0;
        RingCommand(p->image, GPU_FILL, 0, 0, whole, g->theme.body);
    }
    p->drawn = true;
    p->close_asked = false;
    DrawGpu(g, p, req, NULL);
    return 0;
}
#endif

// Whether the request names the client's writable image, or none for a window that has none.
static Bool DrawPage(class Pane *p, U32 page)
{
    U32 bytes = p->surface_w * p->surface_h;

    if (p->drawable) {
        return page == 0;
    }
    return (page == GUI_HEADER_BYTES || page == GUI_HEADER_BYTES + bytes) && p->surface != p->shared_base + page;
}

// Runs the copied list into the window, with page the client's writable image.
static I32 DrawRun(class GuiState *g, class Pane *p, GuiDraw *req)
{
    I32 bounds[4];
    I32 merged[4];
    DlTarget t;

    if (!DrawPage(p, req->page)) {
        return KERR_INVALID;
    }
    t.pixels = p->surface;
    t.stride = p->surface_w;
    t.height = p->surface_h;
    t.page = p->drawable ? NULL : p->shared_base + req->page;
    t.font = software_font();
    t.smooth = aevum_smooth_font;
    t.surfaces = pixmaps;
    t.surface_count = PIXMAPS;
    t.owner = p->events;
#ifdef GUI_V2
    if (p->frame != g->frame || g->lent || g->reopen || p->starved ||
        ((p->drawn || !p->drawable) && ViewLost(g, p))) {
        return DrawSkip(g, p, &t, req);
    }
    if (p->drawable) {
        return DrawableRun(g, p, &t, req);
    }
    if (GpuReady(g, p)) {
        if (dl_check(&t, draw_words, req->list.size / 4) != 0) {
            return KERR_INVALID;
        }
        if (p->draw_gpu || GpuStart(p)) {
            p->drawn = true;
            p->close_asked = false;
            DrawGpu(g, p, req, p->shared_base + req->page);
            return 0;
        }
    }
    if (p->draw_gpu) {
        DrawExpose(p);
    }
    // A step begun on the GPU goes on in the GUI's copy and no longer holds the frame (DrawHold):
    // the expose has the client draw the whole window again.
    p->draw_open = false;
    p->draw_late = false;
#endif
    if (dl_run(&t, draw_words, req->list.size / 4, bounds) != 0) {
        return KERR_INVALID;
    }
    PixelsUnion(bounds, p->draw_held, merged);
    memcpy(p->draw_held, merged, sizeof(merged));
    if (!(req->flags & GUI_DRAW_CONTINUES)) {
        PixelsUnion(p->draw_held, p->patch, merged);
        memcpy(p->patch, merged, sizeof(merged));
        memset(p->draw_held, 0, sizeof(p->draw_held));
    }
    p->drawn = true;
    p->close_asked = false;
    return 0;
}

static I32 DrawRequest(class GuiState *g, KMessage *msg)
{
    GuiDraw req;
    class Pane *p;
    I32 slot;
    I32 result;
    Bool bound;

    if (msg->size != sizeof(req)) {
        return KERR_INVALID;
    }
    memcpy(&req, msg->data, sizeof(req));
    slot = SurfaceFind(g, req.window);
    if (slot < 0) {
        return KERR_NOT_FOUND;
    }
    p = &g->panes[slot];
    if (p->task != msg->sender || ClientPort(p->task) != p->events) {
        return KERR_INVALID;
    }
    bound = p->draw_handle != 0;
    result = DrawCopy(g, p, &req.list);
    result = result != 0 ? result : DrawRun(g, p, &req);
    if (!bound && result == 0) {
        "GUI lists %d\n", slot;
    }
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
