/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// LIBGUI v1. A shared pane holds the front image through repaints and frame changes.
// Only the client writes the other image. The GUI alone changes which one it displays.
static I32 service_port;
#ifdef GUI_V2
static U0 DeskBelow(class GuiState *g, I32 slot, I32 under); // windows.HC
#endif

static U0 ServiceStart()
{
    service_port = PortCreate(GUI_SERVICE);
    if (service_port < 0) {
        "GUI service error %d\n", service_port;
    }
}

static I32 ClientPort(U32 task)
{
    U8 name[PORT_NAME_SIZE];

    gui_mailbox(name, task);
    return PortFind(name);
}

// A reused task slot or a second instance has a different mailbox handle. A reserved tile has no
// client yet, and closes when PaneReserveEnded says.
static U0 ClientCheck(class GuiState *g, I32 i)
{
    class Pane *p = &g->panes[i];

    if (p->reserved_task ? PaneReserveEnded(p) : ClientPort(p->task) != p->events) {
        if (p->reserved_task && TermTileShell(g, i)) {
            return;
        }
        PaneClose(g, i);
    }
}

// Checks an open request from sender before anything changes: 0, or the KERR its refusal replies.
static I32 ClientValid(class GuiState *g, U32 sender, GuiOpenRequest *req)
{
    class Pane *p;

    if (req->handle == clipboard.handle || !PixelsSize(req->width, req->height) ||
        !req->title[0] || req->title[GUI_TITLE_BYTES - 1] ||
        req->events <= 0 || ClientPort(sender) != req->events) {
        return KERR_INVALID;
    }
    for (I32 i = 0; i < GUI_PANES_MAX; i++) {
        p = &g->panes[i];
        if (p->used && (p->events == req->events || p->shared_id == req->handle ||
                        p->control == req->handle || p->draw_handle == req->handle)) {
            return KERR_EXISTS;
        }
    }
    return 0;
}

// Maps bytes of a client's shared range: its base, or NULL with nothing held. A map that fails for
// want of memory can keep the hold it took, which would keep the client's range after it ended. The
// GUI holds none of these ranges before it maps them (SurfaceInUse, ClientValid, DrawBind).
static U8 *ShareMap(I32 handle, U32 bytes)
{
    U8 *base = ShmMap(handle, 0, bytes);

    if (base == NULL) {
        ShmClose(handle);
    }
    return base;
}

// The bytes an open request's range has with two images in it.
static U32 ClientBytes(GuiOpenRequest *req)
{
    return GUI_HEADER_BYTES + 2 * req->width * req->height;
}

// Gives shared pane slot the request's images, mapped at base, and focuses it when its frame is
// shown and focus is set.
static U0 ClientBind(class GuiState *g, I32 slot, U32 sender, GuiOpenRequest *req, U8 *base, Bool focus)
{
    class Pane *p = &g->panes[slot];

    p->task = sender;
    StartDone(sender);
    TermTreeAdopt(p, sender);
    p->events = req->events;
    p->shared_id = req->handle;
    p->shared_base = base;
    p->surface = base + GUI_HEADER_BYTES;
    p->surface_w = req->width;
    p->surface_h = req->height;
    if (p->frame == g->frame && focus) {
        FocusSet(g, slot);
        CmdlineFocus(g, false);
    }
}

// Gives a reserved tile (PaneReserve) the window of a valid open request from sender, whose range has
// bytes, under the window's title. Returns the pane's slot or a negative KERR.
static I32 ClientClaim(class GuiState *g, I32 slot, U32 sender, GuiOpenRequest *req, U32 bytes)
{
    class Pane *p = &g->panes[slot];
    U8 *base = ShareMap(req->handle, bytes);

    if (base == NULL) {
        return KERR_INVALID;
    }
    p->reserved_task = 0;
    term_tile_shell[slot] = false;
    strncpy(p->title, req->title, GUI_PATH_MAX - 1);
    p->title_dirty = true;
    p->pages = GUI_RASTER_PAGES;
    ClientBind(g, slot, sender, req, base, true);
    return slot;
}

// Validates an open request from sender, maps bytes of its range and places its pane, in front and focused, unless
// it is an awaited TERM's since whose start the focus moved (term_wait.HC): then just below the
// focused window, unfocused. Returns the pane's slot or a negative KERR.
static I32 ClientAttach(class GuiState *g, U32 sender, GuiOpenRequest *req, U32 bytes)
{
    class Pane *p;
    I32 slot = ClientValid(g, sender, req);
    U8 *base;

    if (slot < 0) {
        return slot;
    }
    base = ShareMap(req->handle, bytes);
    if (base == NULL) {
        return KERR_INVALID;
    }
    g->opening.kind = PANE_SHARED;
    g->opening.w = req->width;
    g->opening.h = req->height;
    p = g->focus < 0 ? NULL : &g->panes[g->focus];
    if (strcmp(req->title, "Logo") == 0 && LogoClient(sender)) {
        slot = PaneFit(g, p, req->title, req->width, req->height);
    } else {
        slot = PaneSplit(g, p, req->title, NULL);
    }
    g->opening.kind = PANE_TEXT;
    if (slot < 0) {
        ShmClose(req->handle);
        Bool told = !StartDone(sender);
#ifdef GUI_V2
        told = told || ON_DESK(g); // DeskOpen has said why
#endif
        if (!told) {
            CmdlineMessage(g, "no room for a pane: ", req->title);
        }
        return KERR_NO_SPACE;
    }
    Bool focus = TermWaitTakes(sender);
    ClientBind(g, slot, sender, req, base, focus);
#ifdef GUI_V2
    if (!focus && ON_DESK(g)) {
        DeskBelow(g, slot, g->focus);
    }
#endif
    return slot;
}

static I32 ClientOpen(class GuiState *g, KMessage *msg)
{
    GuiOpenRequest req;
    I32 slot;

    if (msg->size != sizeof(req)) {
        return KERR_INVALID;
    }
    memcpy(&req, msg->data, sizeof(req));
    slot = ClientAttach(g, msg->sender, &req, ClientBytes(&req));
    return slot < 0 ? slot : 0;
}

// Keep each patch as well as the bounding box, so the upload can pack them
// side by side: two columns far apart cost two columns, not the span between.
// An overlapping patch joins the one it overlaps; too many fall back to the box.
static U0 PatchPart(class Pane *p, I32 *rect)
{
    I32 n = p->patch_part_count;
    I32 merged[4];
    for (I32 i = 0; i < n && n <= GUI_PATCH_PARTS; i++) {
        I32 *part = p->patch_parts + i * 4;
        if (rect[0] < part[0] + part[2] && part[0] < rect[0] + rect[2] &&
            rect[1] < part[1] + part[3] && part[1] < rect[1] + rect[3]) {
            PixelsUnion(rect, part, merged);
            memcpy(part, merged, sizeof(merged));
            return;
        }
    }
    if (n < GUI_PATCH_PARTS) {
        memcpy(p->patch_parts + n * 4, rect, sizeof(merged));
    }
    p->patch_part_count = n < GUI_PATCH_PARTS ? n + 1 : GUI_PATCH_PARTS + 1;
}

// A patch leaves ownership unchanged. Copy before acknowledging so the
// client can immediately reuse its back page, even while hidden or lent.
static I32 ClientPatch(class Pane *p, GuiPatch *patch)
{
    I32 x = patch->x;
    I32 y = patch->y;
    I32 w = patch->width;
    I32 h = patch->height;
    I32 stride = p->surface_w;
    if (x < 0 || y < 0 || w < 1 || h < 1 || x > stride - w || y > p->surface_h - h) {
        return KERR_INVALID;
    }
    I32 at = y * stride + x;
    U8 *src = p->shared_base + patch->page.offset;
    if (w == stride && !(w & 3)) {
        __builtin_movew((U32 *)(p->surface + at), (U32 *)(src + at), w * h / 4);
    } else if (w == stride) {
        __builtin_moveb(p->surface + at, src + at, w * h);
    } else {
        AevumRect part;
        aevum_rect_set(&part, p->surface + at, src + at, stride, stride, w, h);
        if (aevum_copy_rect(&part)) {
            return KERR_IO;
        }
    }
    I32 rect[4] = {x, y, w, h};
    I32 merged[4];
    PixelsUnion(rect, p->patch, merged);
    memcpy(p->patch, merged, sizeof(merged));
    PatchPart(p, rect);
    return 0;
}

static I32 ClientRequest(class GuiState *g, KMessage *msg)
{
    KSharedRange range;
    GuiPatch patch;
    GuiPatchPair pair;
    I32 i;
    class Pane *p;
    U32 bytes;

    if (msg->type == GUI_OPEN) {
        return ClientOpen(g, msg);
    }
    if (msg->type == GUI_CLOSE && msg->size == sizeof(I32)) {
        memcpy(&range.handle, msg->data, sizeof(I32));
    } else if (msg->type == GUI_PRESENT_RECT && msg->size == sizeof(pair)) {
        memcpy(&pair, msg->data, sizeof(pair));
        range = pair.page;
    } else if (msg->type == GUI_PRESENT_RECT && msg->size == sizeof(patch)) {
        memcpy(&patch, msg->data, sizeof(patch));
        range = patch.page;
    } else if (msg->type == GUI_PRESENT && msg->size == sizeof(range)) {
        memcpy(&range, msg->data, sizeof(range));
    } else {
        return KERR_INVALID;
    }
    for (i = 0; i < GUI_PANES_MAX; i++) {
        p = &g->panes[i];
        if (!p->used || p->kind != PANE_SHARED || p->shared_id != range.handle) {
            continue;
        }
        if (p->task != msg->sender || ClientPort(p->task) != p->events) {
            return KERR_INVALID;
        }
        if (msg->type == GUI_CLOSE) {
            PaneClose(g, i);
            return 0;
        }
        if (p->drawable) {
            return KERR_INVALID; // it has no image to present
        }
        p->close_asked = false;
        bytes = p->surface_w * p->surface_h;
        if (range.size != bytes || (range.offset != GUI_HEADER_BYTES &&
            range.offset != GUI_HEADER_BYTES + bytes) ||
            p->surface == p->shared_base + range.offset) {
            return KERR_INVALID;
        }
#ifdef GUI_V2
        // A present over a window drawn on the GPU lands in the GUI's stale copy: redraw it all.
        if (p->draw_gpu) {
            DrawExpose(p);
        }
#endif
        if (msg->type == GUI_PRESENT_RECT) {
            if (msg->size == sizeof(pair)) {
                // Validate both before changing the front page.
                I32 *r = pair.rects + 4;
                if (r[0] < 0 || r[1] < 0 || r[2] < 1 || r[3] < 1 ||
                    r[0] > p->surface_w - r[2] || r[1] > p->surface_h - r[3]) {
                    return KERR_INVALID;
                }
                patch.page = range;
                memcpy(&patch.x, pair.rects, 4 * sizeof(I32));
                if (ClientPatch(p, &patch)) {
                    return KERR_INVALID;
                }
                memcpy(&patch.x, r, 4 * sizeof(I32));
            }
            return ClientPatch(p, &patch);
        }
        memset(p->patch, 0, sizeof(p->patch));
        p->patch_part_count = 0;
        p->surface = p->shared_base + range.offset;
#ifdef GUI_V2
        p->copy_stale = false;
#endif
        p->shared_dirty = true;
        return 0;
    }
    return KERR_NOT_FOUND;
}

// Bound work per turn, after the TERM task trees (task_tree.HC). A one-way post cannot establish a
// buffer handoff: the only ones with a meaning are the object server's (registry.HC).
// Serves the requests waiting at the service port. Returns how many.
static I32 ServiceDrain(class GuiState *g)
{
    KMessage msg;
    I32 i;
    I32 result;

    TermTreeTurn(g);
    if (service_port < 0) {
        return 0;
    }
    for (i = 0; i < PORT_DEPTH; i++) {
        if (MsgReceive(service_port, &msg, MSG_POLL) != 0) {
            break;
        }
        if (msg.token) {
            if (msg.type >= GUI_CLIP_SET && msg.type <= GUI_CLIP_CLEAR) {
                result = ClipRequest(g, &msg);
            } else if (msg.type == GUI_CONSOLE_OPEN) {
                result = ConsoleLaunch(g, &msg, service_port);
            } else if (msg.type == GUI_THEME_GET) {
                result = ThemeGet(g, &msg);
            } else if (msg.type == GUI_STATUS_GET) {
                result = StatusGet(&msg);
            } else if (msg.type == GUI_OPEN_KIT || msg.type == GUI_IMAGES || msg.type == GUI_OPEN_DRAWABLE) {
                result = SurfaceRequest(g, &msg);
                msg.size = 0;
            } else if (msg.type == GUI_MENU_SET) {
                result = MenuSet(g, &msg);
                msg.size = 0;
            } else if (msg.type == GUI_DRAW) {
                result = DrawRequest(g, &msg);
                msg.size = 0;
            } else if (msg.type >= GUI_SURFACE_LOAD && msg.type <= GUI_SURFACE_STOCK) {
                result = PixmapRequest(g, &msg);
            } else if (msg.type == GUI_CONSOLE_FOCUS || msg.type == GUI_CONSOLE_CLOSE) {
                result = ConsoleControl(g, &msg);
                msg.size = 0;
            } else {
                result = ClientRequest(g, &msg);
                msg.size = 0;
            }
            msg.type = result;
            MsgReply(msg.token, &msg);
        } else {
            RegistryEvent(g, &msg);
        }
    }
    SurfaceFlush(g);
    return i;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
