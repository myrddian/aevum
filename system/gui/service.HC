/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// LIBGUI v1. A shared pane holds the front image through repaints and frame changes.
// Only the client writes the other image. The GUI alone changes which one it displays.
static I32 service_port;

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

// A reused task slot or a second instance has a different mailbox handle.
static U0 ClientCheck(class GuiState *g, I32 i)
{
    class Pane *p = &g->panes[i];

    if (ClientPort(p->task) != p->events) {
        PaneClose(g, i);
    }
}

static I32 ClientOpen(class GuiState *g, KMessage *msg)
{
    GuiOpenRequest req;
    class Pane *p;
    I32 slot;
    U32 bytes;
    U8 *base;
    I32 i;

    if (msg->size != sizeof(req)) {
        return KERR_INVALID;
    }
    memcpy(&req, msg->data, sizeof(req));
    if (req.handle == clipboard.handle || !PixelsSize(req.width, req.height) ||
        !req.title[0] || req.title[GUI_TITLE_BYTES - 1] ||
        req.events <= 0 || ClientPort(msg->sender) != req.events) {
        return KERR_INVALID;
    }
    for (i = 0; i < GUI_PANES_MAX; i++) {
        p = &g->panes[i];
        if (p->used && (p->events == req.events || p->shared_id == req.handle ||
                        p->control == req.handle)) {
            return KERR_EXISTS;
        }
    }
    bytes = GUI_HEADER_BYTES + 2 * req.width * req.height;
    base = ShmMap(req.handle, 0, bytes);
    if (base == NULL) {
        return KERR_INVALID;
    }
    g->opening.kind = PANE_SHARED;
    g->opening.w = req.width;
    g->opening.h = req.height;
    p = g->focus < 0 ? NULL : &g->panes[g->focus];
    if (strcmp(req.title, "Logo") == 0 && LogoClient(msg->sender)) {
        slot = PaneFit(g, p, req.title, req.width, req.height);
    } else {
        slot = PaneSplit(g, p, req.title, NULL);
    }
    g->opening.kind = PANE_TEXT;
    if (slot < 0) {
        ShmClose(req.handle);
        return KERR_NO_SPACE;
    }
    p = &g->panes[slot];
    p->task = msg->sender;
    p->events = req.events;
    p->shared_id = req.handle;
    p->shared_base = base;
    p->surface = base + GUI_HEADER_BYTES;
    p->surface_w = req.width;
    p->surface_h = req.height;
    FocusSet(g, slot);
    CmdlineFocus(g, false);
    return 0;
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
    } else if (!((x | w) & 3)) {
        for (I32 row = 0; row < h; row++) {
            __builtin_movew((U32 *)(p->surface + at), (U32 *)(src + at), w / 4);
            at += stride;
        }
    } else {
        for (I32 row = 0; row < h; row++) {
            __builtin_moveb(p->surface + at, src + at, w);
            at += stride;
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
        bytes = p->surface_w * p->surface_h;
        if (range.size != bytes || (range.offset != GUI_HEADER_BYTES &&
            range.offset != GUI_HEADER_BYTES + bytes) ||
            p->surface == p->shared_base + range.offset) {
            return KERR_INVALID;
        }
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
        p->shared_dirty = true;
        return 0;
    }
    return KERR_NOT_FOUND;
}

// Bound work per turn. A one-way post cannot establish a buffer handoff.
static U0 ServiceDrain(class GuiState *g)
{
    KMessage msg;
    I32 i;
    I32 result;

    if (service_port < 0) {
        return;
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
            } else if (msg.type == GUI_CONSOLE_FOCUS || msg.type == GUI_CONSOLE_CLOSE) {
                result = ConsoleControl(g, &msg);
                msg.size = 0;
            } else {
                result = ClientRequest(g, &msg);
                msg.size = 0;
            }
            msg.type = result;
            MsgReply(msg.token, &msg);
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
