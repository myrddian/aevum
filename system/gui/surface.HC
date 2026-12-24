/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Resizable pixel windows (gui.v1 types 13, 14 and 25). GUI_OPEN_KIT opens a shared window on DESKTOP,
// showing DESKTOP first when a tiled frame is shown, and records the client's least body size. A
// request it refuses leaves the frame shown as it was. A request from a task that a reserved tile
// waits for (PaneReserve), or from a task it started, fills that tile instead, in whatever frame
// it is, and the client is told the tile's body as a resize at once; a layout change that moves
// the tile tells it again (layout.HC). The body it is told is never under the least size.
// The sizing control stops at that size, rounded up to whole cells. When a release of [#], a zoom
// or a restore changes the body, the client gets GUI_EVENT_RESIZE with the new body size, posted
// again each turn while its queue is full. The window keeps showing the old image, clipped, until
// the client's GUI_IMAGES hands over a range of images in the new size. V1 has no DESKTOP: there
// GUI_OPEN_KIT opens an ordinary fixed window and GUI_IMAGES is refused.
//
// GUI_OPEN_DRAWABLE opens the same window without images, on V2 only: its program draws it with lists,
// which run in its texture and nowhere else (DrawableRun), and its GUI_IMAGES names only a size
// (DrawableSize) unless it brings a range of images, after which it is as any other.

// Whether handle names a range the session already holds.
static Bool SurfaceInUse(class GuiState *g, I32 handle)
{
    I32 i;

    if (handle == clipboard.handle) {
        return true;
    }
    for (i = 0; i < GUI_PANES_MAX; i++) {
        class Pane *p = &g->panes[i];
        if (p->used && (p->shared_id == handle || p->control == handle || p->draw_handle == handle)) {
            return true;
        }
    }
    return false;
}

static Bool SurfaceSize(I32 w, I32 h)
{
    return PixelsSize(w, h) && h <= GUI_KIT_H_MAX;
}

// Fills reserved tile slot with a valid GUI_OPEN_KIT window from sender (SurfaceOpen) and tells
// its client the tile's body when that differs from the images it opened with.
static I32 SurfaceTile(class GuiState *g, I32 slot, U32 sender, GuiOpenRequest *req, GuiOpenKit *kit, U32 bytes)
{
    I32 result = ClientClaim(g, slot, sender, req, bytes);
    class Pane *p = &g->panes[slot];

    if (result < 0) {
        return result;
    }
    p->least_w = kit->min_w;
    p->least_h = kit->min_h;
    p->told_w = kit->width;
    p->told_h = kit->height;
#ifdef GUI_V2
    p->resizable = true;
    SurfaceResized(p);
#endif
    return 0;
}

// The reserved tile that task, or the task that started it or one before that, waits for, or -1.
// A tile whose task has ended, or whose id a later task reuses, or whose time is up, waits for none.
static I32 SurfaceReserved(class GuiState *g, I32 task)
{
    KTaskInfo info;
    I32 depth;
    I32 i;

    for (depth = 0; depth < PANE_TASKS && task > 1; depth++) {
        for (i = 0; i < GUI_PANES_MAX; i++) {
            class Pane *p = &g->panes[i];
            if (p->used && p->kind == PANE_SHARED && p->reserved_task == task && !PaneReserveEnded(p)) {
                return i;
            }
        }
        if (TaskInfo(task, &info) != 0) {
            return -1;
        }
        task = info.parent;
    }
    return -1;
}

// Opens the window. A drawable is given its kind by its caller, before anything can draw it.
static I32 SurfacePlace(class GuiState *g, KMessage *msg, Bool drawable)
{
    GuiOpenKit kit;
    GuiOpenRequest req;
    I32 slot;

    if (msg->size != sizeof(kit)) {
        return KERR_INVALID;
    }
    memcpy(&kit, msg->data, sizeof(kit));
    if (!SurfaceSize(kit.width, kit.height) || kit.min_w < 4 || kit.min_w > kit.width || kit.min_h < 1 ||
        kit.min_h > kit.height) {
        return KERR_INVALID;
    }
    req.events = kit.events;
    req.handle = kit.handle;
    req.width = kit.width;
    req.height = kit.height;
    memcpy(req.title, kit.title, GUI_TITLE_BYTES);
    slot = ClientValid(g, msg->sender, &req);
    if (slot < 0) {
        return slot;
    }
    U32 bytes = drawable ? GUI_DRAWABLE_BYTES : ClientBytes(&req);
    I32 reserved = SurfaceReserved(g, msg->sender);
    if (reserved >= 0) {
        return SurfaceTile(g, reserved, msg->sender, &req, &kit, bytes);
    }
#ifdef GUI_V2
    Bool shown = !ON_DESK(g);
    if (shown) {
        DeskToggle(g);
    }
#endif
    slot = ClientAttach(g, msg->sender, &req, bytes);
    if (slot < 0) {
#ifdef GUI_V2
        if (shown) {
            DeskToggle(g);
        }
#endif
        return slot;
    }
    class Pane *p = &g->panes[slot];
#ifdef GUI_V2
    p->resizable = ON_DESK(g);
#endif
    p->least_w = kit.min_w;
    p->least_h = kit.min_h;
    // A body rounded up to whole cells needs no event, but one that DeskOpen made shorter than the
    // images, above the taskbar, is told at once.
    p->told_w = p->w;
    p->told_h = kit.height > p->h - GUI_CELL_H ? kit.height : p->h - GUI_CELL_H;
#ifdef GUI_V2
    SurfaceResized(p);
#endif
    return 0;
}

// The shared window whose images handle names, or -1.
static I32 SurfaceFind(class GuiState *g, I32 handle)
{
    I32 i;

    for (i = 0; i < GUI_PANES_MAX; i++) {
        if (g->panes[i].used && g->panes[i].kind == PANE_SHARED && g->panes[i].shared_id == handle) {
            return i;
        }
    }
    return -1;
}

static I32 SurfaceOpen(class GuiState *g, KMessage *msg)
{
    Bool drawable = msg->type == GUI_OPEN_DRAWABLE;

#ifdef GUI_V2
    if (drawable && !CompactDisplay()) {
        return KERR_INVALID;
    }
#else
    if (drawable) {
        return KERR_INVALID;
    }
#endif
    I32 result = SurfacePlace(g, msg, drawable);
    if (drawable && result == 0) {
        GuiOpenKit kit;
        memcpy(&kit, msg->data, sizeof(kit));
        class Pane *p = &g->panes[SurfaceFind(g, kit.handle)];
        p->drawable = true;
        p->surface = NULL;
#ifdef GUI_V2
        p->copy_stale = true; // for good: there is no copy
#endif
    }
    return result;
}

#ifdef GUI_V2
// The window's new image is drawn whole. In a tiled frame it is packed with the others in the
// screen-sized staging allocation (staging.HC), whose space the old one keeps until the next layout:
// a tile that grows, as TERM's first window does to fill its tile, would not fit. So the frame is
// laid out again.
static U0 SurfaceRedraw(class GuiState *g, class Pane *p)
{
    WindowDamage(g, p);
    if (p->frame == g->frame && !ON_DESK(g)) {
        g->dirty |= GUI_DIRTY_DESKTOP;
    }
}
#endif

#ifdef GUI_V2
// What the pane's old image and the lists drawn into it left is gone: it gets a new texture.
static U0 SurfaceForget(class Pane *p)
{
    TextureRetire(p);
    p->image = 0;
    p->pages = GUI_RASTER_PAGES;
    memset(p->patch, 0, sizeof(p->patch));
    p->patch_part_count = 0;
}

// A new size for a window without images. Its next list is its first in a new texture (DrawableRun).
static I32 DrawableSize(class GuiState *g, I32 slot, GuiImages *s)
{
    class Pane *p = &g->panes[slot];

    p->surface_w = s->width;
    p->surface_h = s->height;
    p->drawn = false;
    p->draw_gpu = false;
    p->draw_open = false;
    p->draw_late = false;
    memset(p->draw_held, 0, sizeof(p->draw_held));
    SurfaceForget(p);
    SurfaceRedraw(g, p);
    "GUI surface %d %d\n", slot, desk_textures;
    return 0;
}
#endif

// Moves a resizable window to the client's new range. The GUI shows image A of it next, in full.
static I32 SurfaceReplace(class GuiState *g, KMessage *msg)
{
    GuiImages s;
    class Pane *p;
    I32 slot;
    U8 *base;

    if (msg->size != sizeof(s)) {
        return KERR_INVALID;
    }
    memcpy(&s, msg->data, sizeof(s));
    if (!SurfaceSize(s.width, s.height)) {
        return KERR_INVALID;
    }
    slot = SurfaceFind(g, s.old_handle);
    if (slot < 0) {
        return KERR_NOT_FOUND;
    }
    p = &g->panes[slot];
    if (p->task != msg->sender || ClientPort(p->task) != p->events || !p->resizable) {
        return KERR_INVALID;
    }
#ifdef GUI_V2
    if (p->drawable && s.new_handle == 0) {
        return DrawableSize(g, slot, &s);
    }
#endif
    if (SurfaceInUse(g, s.new_handle)) {
        return KERR_INVALID;
    }
    base = ShareMap(s.new_handle, GUI_HEADER_BYTES + 2 * s.width * s.height);
    if (base == NULL) {
        return KERR_INVALID;
    }
    if (p->draw_handle == p->shared_id) {
        p->draw_handle = 0; // a drawable's commands were in the range that goes
    }
    p->drawable = false;
    ShmClose(p->shared_id);
    p->shared_id = s.new_handle;
    p->shared_base = base;
    p->surface = base + GUI_HEADER_BYTES;
    p->surface_w = s.width;
    p->surface_h = s.height;
    p->shared_dirty = true;
#ifdef GUI_V2
    SurfaceForget(p);
    p->copy_stale = false;
    if (p->draw_gpu) {
        DrawExpose(p);
    }
    SurfaceRedraw(g, p);
    // The window textures still held, for tests that look for a leak.
    "GUI surface %d %d\n", slot, desk_textures;
#endif
    return 0;
}

static I32 SurfaceRequest(class GuiState *g, KMessage *msg)
{
    return msg->type == GUI_IMAGES ? SurfaceReplace(g, msg) : SurfaceOpen(g, msg);
}

// Posts the resize and expose events that a full queue held back, an expose only with the display in
// hand (DrawExpose).
static U0 SurfaceFlush(class GuiState *g)
{
    I32 i;

    for (i = 0; i < GUI_PANES_MAX; i++) {
        class Pane *p = &g->panes[i];
        if (p->used && p->kind == PANE_SHARED && p->size_event && PostInput(p, p->size_event)) {
            p->size_event = 0;
        }
        if (p->used && p->kind == PANE_SHARED && p->expose_pending && GraphicsOwned() &&
            PostOrdered(p, GUI_EVENT_EXPOSE)) {
            p->expose_pending = false;
        }
    }
}

#ifdef GUI_V2
// The sizing control's least window: the client's least body under the title, in whole cells, and
// at most the desktop's tallest window, so that a least body over 720 on V2 cannot reach the taskbar;
// such a client is told its least body and its image is clipped.
static I32 SurfaceLeastW(class Pane *p)
{
    I32 w = (p->least_w + GUI_CELL_W - 1) & ~(GUI_CELL_W - 1);

    return p->resizable && w > DESK_MIN_W ? w : DESK_MIN_W;
}

static I32 SurfaceLeastH(class Pane *p)
{
    I32 h = ((p->least_h + GUI_CELL_H - 1) & ~(GUI_CELL_H - 1)) + GUI_CELL_H;

    if (h > DESK_BOTTOM - GUI_CELL_H) {
        h = DESK_BOTTOM - GUI_CELL_H;
    }
    return p->resizable && h > DESK_MIN_H ? h : DESK_MIN_H;
}

// After a sizing release, a zoom, a restore or a layout change: tells a resizable window's client
// of a new body, never under its least size, in a width of whole words as images take.
static U0 SurfaceResized(class Pane *p)
{
    I32 least_w = (p->least_w + 3) & ~3;
    I32 w = p->w > least_w ? p->w : least_w;
    I32 h = p->h - GUI_CELL_H > p->least_h ? p->h - GUI_CELL_H : p->least_h;

    if (!p->resizable || (w == p->told_w && h == p->told_h)) {
        return;
    }
    p->told_w = w;
    p->told_h = h;
    p->size_event = GUI_EVENT_RESIZE | (U32)h << 11 | (U32)w;
    if (PostInput(p, p->size_event)) {
        p->size_event = 0;
    }
}
#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
