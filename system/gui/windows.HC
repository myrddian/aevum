/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// One floating frame. Stack slots are pane numbers, back to front.
// A hidden window keeps its console, shared image and place in the task strip.
#define DESK_BOTTOM (GUI_CMDLINE_ROW * GUI_CELL_H)
#define DESK_MIN_W 192
#define DESK_MIN_H 80
#define DESK_BUTTON 24

static I32 stack_order[DESK_LIMIT];
static I32 stack_size;
static I32 desk_return;
static I32 held_window = -1;
static I32 held_object = -1;
static Bool sizing, swallow;
static I32 offset_x, offset_y;
static CoreResource retired[GUI_PANES_MAX];

static I32 DeskClamp(I32 n, I32 low, I32 high)
{
    return n < low ? low : (n > high ? high : n);
}

static U0 DeskCancel()
{
    held_window = -1;
    held_object = -1;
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
        DeskDirty(g);
    }
}

static I32 DeskOpen(class GuiState *g, U8 *path, U8 *args)
{
    I32 slot = PaneSlot(g);
    I32 w = 544;
    I32 h = 336;
    if (slot < 0 || stack_size >= DESK_LIMIT) {
        CmdlineMessage(g, "Close a window first", "");
        return -1;
    }
    if (g->opening.kind != PANE_TEXT) {
        w = DeskClamp((g->opening.w + 7) & ~7, DESK_MIN_W, GUI_WIDTH);
        h = DeskClamp(((g->opening.h + 15) & ~15) + 16, DESK_MIN_H, DESK_BOTTOM - 16);
    }
    I32 x = DeskClamp(144 + 112 * (stack_size % 4), 0, GUI_WIDTH - w);
    I32 y = DeskClamp(96 + 48 * (stack_size % 5), 16, DESK_BOTTOM - h);
    if (PaneOpen(&g->panes[slot], slot, path, args, x, y, w, h, &g->opening) != 0) {
        return -1;
    }
    g->panes[slot].frame = g->frame;
    g->panes[slot].node = -1;
    stack_order[stack_size++] = slot;
    DeskDirty(g);
    return slot;
}

static U0 DeskClose(class GuiState *g, I32 slot)
{
    class Pane *p = &g->panes[slot];
    class GuiFrame *f = &g->frames[p->frame];
    if (p->texture) {
        // Close may arrive while another program owns the graphics device.
        retired[slot] = p->texture;
    }
    if (p->events == capture_port) {
        capture_port = 0;
    }
    if (held_window == slot) {
        held_window = -1;
    }
    DeskRemove(slot);
    PaneEnd(p, slot);
    "GUI close %d\n", slot;
    if (f->focus == slot) {
        f->focus = DeskTop(g);
        if (g->frame == p->frame) {
            FocusSet(g, f->focus);
        }
    }
    if (g->frame == p->frame) {
        DeskDirty(g);
    }
}

static U0 DeskZoom(class GuiState *g, I32 slot)
{
    class Pane *p = &g->panes[slot];
    if (!p->zoomed) {
        p->saved_x = p->x;
        p->saved_y = p->y;
        p->saved_w = p->w;
        p->saved_h = p->h;
        PaneMove(p, slot, 0, GUI_CELL_H, GUI_WIDTH, DESK_BOTTOM - GUI_CELL_H);
    } else {
        PaneMove(p, slot, p->saved_x, p->saved_y, p->saved_w, p->saved_h);
    }
    p->zoomed = !p->zoomed;
    DeskDirty(g);
}

// Snap once per input batch. Moving a window keeps the console ring intact.
static U0 DeskDrag(class GuiState *g)
{
    if (held_window < 0) {
        return;
    }
    class Pane *p = &g->panes[held_window];
    I32 x = (g->pointer_x - offset_x + 4) & ~7;
    I32 y = (g->pointer_y - offset_y + 8) & ~15;
    I32 w = p->w;
    I32 h = p->h;
    if (sizing) {
        w = DeskClamp(x, DESK_MIN_W, GUI_WIDTH - p->x);
        h = DeskClamp(y, DESK_MIN_H, DESK_BOTTOM - p->y);
        x = p->x;
        y = p->y;
    } else {
        x = DeskClamp(x, 0, GUI_WIDTH - w);
        y = DeskClamp(y, GUI_CELL_H, DESK_BOTTOM - h);
    }
    if (p->x != x || p->y != y || p->w != w || p->h != h) {
        PaneMove(p, held_window, x, y, w, h);
        DeskDirty(g);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
