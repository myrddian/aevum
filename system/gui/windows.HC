/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// One floating frame. Stack slots are pane numbers, back to front.
// A hidden window keeps its console, shared image and place in the task strip.
static I32 desk_bottom = GUI_CMDLINE_ROW * GUI_CELL_H; // the taskbar's top on the V2 display (GuiStart)
#define DESK_BOTTOM desk_bottom
#define DESK_MIN_W 192
#define DESK_MIN_H 80
#define DESK_BUTTON 24

static I32 stack_order[DESK_LIMIT];
static I32 stack_size;
static I32 desk_return;
static I32 held_window = -1;
static I32 held_object = -1;
static Bool sizing, swallow, preview;
static Bool drag_ready, captured;
static CoreRect drag_source;
static I32 offset_x, offset_y;
// Window textures to release at the next frame. retired holds at most one a slot: the compositor
// allocates a window's next texture only after releasing all of them, so a pane with a live texture
// never has one pending there. retired_start holds the texture GpuStart replaced (draw_gpu.HC), which
// a pane with a live texture may have pending: the two never overwrite each other, so a window that
// closes in the same turn as its first GPU list leaks neither.
static CoreResource retired[GUI_PANES_MAX];
static CoreResource retired_start[GUI_PANES_MAX];
static I32 desk_textures; // window textures allocated and not yet released

// Has the pane's texture released when the next frame starts, DESKTOP or tiled (TexturesRelease).
// Close may arrive while another program owns the graphics device.
static U0 TextureRetire(class Pane *p, I32 slot)
{
    if (p->texture) {
        retired[slot] = p->texture;
        p->texture = 0;
    }
}

static I32 DeskClamp(I32 n, I32 low, I32 high)
{
    return n < low ? low : (n > high ? high : n);
}

static U0 DeskCancel()
{
    if (captured) {
        LayoutDamage(drag_source);
        captured = false;
    }
    if (held_window >= 0 && CompactDisplay()) {
        compact_present = true;
    }
    held_window = -1;
    held_object = -1;
    preview = false;
    swallow = false;
}

static U0 DeskToggle(class GuiState *g)
{
    if (ON_DESK(g)) {
        FrameSwitch(g, g->frames[desk_return].name);
    } else {
        desk_return = g->frame;
        FrameSwitch(g, DESK_NAME);
    }
}

static I32 DeskTop(class GuiState *g)
{
    for (I32 z = stack_size - 1; z >= 0; z--) {
        if (!g->panes[stack_order[z]].hidden) {
            return stack_order[z];
        }
    }
    return -1;
}

static I32 DeskHit(class GuiState *g)
{
    for (I32 z = stack_size - 1; z >= 0; z--) {
        I32 slot = stack_order[z];
        class Pane *p = &g->panes[slot];
        I32 x = g->pointer_x - p->x;
        I32 y = g->pointer_y - p->y;
        if (!p->hidden && x >= 0 && x < p->w && y >= 0 && y < p->h) {
            return slot;
        }
    }
    return -1;
}

static U0 DeskDirty(class GuiState *g)
{
    g->dirty |= GUI_DIRTY_DESKTOP | GUI_DIRTY_DOC;
}

static U0 DeskRemove(I32 slot)
{
    I32 out = 0;
    for (I32 z = 0; z < stack_size; z++) {
        if (stack_order[z] != slot) {
            stack_order[out++] = stack_order[z];
        }
    }
    stack_size = out;
}

static U0 DeskRaise(class GuiState *g, I32 slot)
{
    if (g->panes[slot].hidden || DeskTop(g) != slot) {
        g->panes[slot].hidden = false;
        DeskRemove(slot);
        stack_order[stack_size++] = slot;
        WindowDamage(g, &g->panes[slot]);
    }
}

// Puts window slot just below window under in the stack, or at the bottom when under is in none.
static U0 DeskBelow(class GuiState *g, I32 slot, I32 under)
{
    I32 at = 0;

    DeskRemove(slot);
    for (I32 z = 0; z < stack_size; z++) {
        if (stack_order[z] == under) {
            at = z;
        }
    }
    for (I32 z = stack_size; z > at; z--) {
        stack_order[z] = stack_order[z - 1];
    }
    stack_order[at] = slot;
    stack_size++;
    WindowDamage(g, &g->panes[slot]);
}

static Bool PictureOpen(class GuiState *g, I32 w, I32 h, CoreResource *out); // pictures.HC

static I32 DeskOpen(class GuiState *g, U8 *path, U8 *args)
{
    CoreResource picture = 0;
    I32 slot = PaneSlot(g);
    // Keep 68 x 20 client cells inside the compact desktop frame.
    I32 w = DESK_TEXT_W;
    I32 h = DESK_TEXT_H;
    if (slot < 0 || stack_size >= DESK_LIMIT) {
        CmdlineMessage(g, "Close a window first", "");
        return -1;
    }
    if (g->opening.kind != PANE_TEXT) {
        if (!PictureOpen(g, g->opening.w, g->opening.h, &picture)) {
            CmdlineMessage(g, "Close or minimise a window first", "");
            return -1;
        }
        w = DeskClamp((g->opening.w + 7) & ~7, DESK_MIN_W, GUI_WIDTH);
        h = DeskClamp(((g->opening.h + 15) & ~15) + 16, DESK_MIN_H, DESK_BOTTOM - 16);
    }
    I32 x = DeskClamp(144 + 112 * (stack_size % 4), 0, GUI_WIDTH - w);
    // Windows open where they did above the bottom rows, so a tall one still opens at the top.
    I32 low = DeskClamp(GUI_CMDLINE_ROW * GUI_CELL_H - h, 16, DESK_BOTTOM - h);
    I32 y = DeskClamp(96 + 48 * (stack_size % 5), 16, low);
    if (PaneOpen(&g->panes[slot], slot, path, args, x, y, w, h, &g->opening) != 0) {
        // Nothing has used the picture, so it goes back at once.
        if (picture && core_release(display, picture) == 0) {
            desk_textures--;
        }
        CmdlineMessage(g, "no room for a pane: ", path);
        return -1;
    }
    g->panes[slot].texture = picture;
    g->panes[slot].frame = g->frame;
    g->panes[slot].node = -1;
    stack_order[stack_size++] = slot;
    WindowDamage(g, &g->panes[slot]);
    return slot;
}

static U0 DeskClose(class GuiState *g, I32 slot)
{
    class Pane *p = &g->panes[slot];
    class GuiFrame *f = &g->frames[p->frame];
    TextureRetire(p, slot);
    if (p->events == capture_port) {
        capture_port = 0;
    }
    if (held_window == slot) {
        DeskCancel();
        swallow = true;
    }
    WindowDamage(g, p);
    DeskRemove(slot);
    PaneEnd(p, slot);
    "GUI close %d\n", slot;
    if (f->focus == slot) {
        f->focus = DeskTop(g);
        if (g->frame == p->frame) {
            FocusSet(g, f->focus);
        }
    }
}

// How long a client that the close box asked has to present an image before another press of
// the box closes its window anyway. CREATE can take over a second to draw its save prompt.
#define CLOSE_WAIT_MS 3000

// The close box. A resizable window's client is asked first, with the close request, and closes
// its window itself or keeps it, presenting an image as it answers. The window closes at once when
// it is not resizable or its client's mailbox is gone. A press while a request is outstanding
// closes the window only once CLOSE_WAIT_MS have passed since the request with no image presented,
// as a client that has stopped would not present; an earlier press only posts the request again
// if a full backlog refused it before. A present ends the request, so a later press asks again.
static U0 DeskCloseBox(class GuiState *g, I32 slot)
{
    class Pane *p = &g->panes[slot];

    if (!p->resizable || ClientPort(p->task) != p->events) {
        PaneClose(g, slot);
        return;
    }
    if (!p->close_asked) {
        p->close_asked = true;
        p->close_queued = false;
        p->close_at = TimeMs();
    } else if (TimeMs() - p->close_at >= CLOSE_WAIT_MS) {
        PaneClose(g, slot);
        return;
    }
    if (!p->close_queued) {
        p->close_queued = PostOrdered(p, GUI_EVENT_CLOSE);
    }
    FocusSet(g, slot);
}

static U0 DeskZoom(class GuiState *g, I32 slot)
{
    class Pane *p = &g->panes[slot];
    if (!p->zoomed) {
        p->saved_x = p->x;
        p->saved_y = p->y;
        p->saved_w = p->w;
        p->saved_h = p->h;
        DeskMove(p, slot, 0, GUI_CELL_H, GUI_WIDTH, DESK_BOTTOM - GUI_CELL_H);
    } else {
        DeskMove(p, slot, p->saved_x, p->saved_y, p->saved_w, p->saved_h);
    }
    p->zoomed = !p->zoomed;
    SurfaceResized(p);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
