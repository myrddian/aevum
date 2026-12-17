/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Input routing and focus (GUI plan G2 Task 3). Every event of console 1, the GUI's own, comes
// here. F10 focuses the command line, F11 the next pane and F12 shows the next frame, which, like
// a click on the frame bar, gives the typing back to the frame's pane. While the command line has
// the focus, characters and key presses go to it (cmdline.HC), and a key's release goes where its
// press went; every other key and character event goes to the focused pane's console with
// ConPush, in the frame it is taken. A left press on the frame bar shows that frame, on the
// command line focuses it, on a divider starts a drag and on a pane focuses that pane. Text panes
// never get pointer events (Global Constraints ruling): motion and buttons over a pixel or scene
// pane's body go to its console too, motion in pane-local pixels. Type-9 events, and characters
// while the End/Keep question of a held program waits, go to fullscreen.HC; while a full-screen
// program has the screen nothing else is taken.

#define ROUTE_KEY 1u
#define ROUTE_MOTION 2u
#define ROUTE_BUTTON 3u
#define ROUTE_CHAR 7u
#define ROUTE_GRAPHICS 9u
#define ROUTE_PRESSED 0x10000u
#define ROUTE_F10 67u
#define ROUTE_F11 68u
#define ROUTE_F12 69u
#define ROUTE_LEFT 1u
#define ROUTE_GRAB 4 // a press this many pixels either side of a divider takes it

// Gives the shown frame's pane number pane the focus, or none for -1, and logs GUI focus P when it
// moves. The focused pane's title is drawn in inverse video, and the who line shows its task.
static U0 FocusSet(class GuiState *g, I32 pane)
{
    Bool moved = pane != g->focus;

#ifdef GUI_V2
    if (moved && ON_DESK(g)) {
        DeskFocus(g, g->focus);
        g->dirty |= GUI_DIRTY_DOC;
    }
#endif
    if (g->focus >= 0) {
        g->panes[g->focus].focused = false;
        g->panes[g->focus].title_dirty = true;
    }
    g->focus = pane;
    g->frames[g->frame].focus = pane;
    WhoCheck(g);
    if (pane < 0) {
        return;
    }
#ifdef GUI_V2
    if (ON_DESK(g)) {
        DeskRaise(g, pane);
        if (moved) {
            DeskFocus(g, pane);
        }
    }
#endif
    g->panes[pane].focused = true;
    g->panes[pane].title_dirty = true;
    if (moved) {
        "GUI focus %d\n", pane;
    }
}

// F11: the shown frame's next pane after the focused one, in pane-number order, round to the
// first. The command line loses the focus.
static U0 FocusNext(class GuiState *g)
{
    I32 i;
    I32 pane;

    for (i = 1; i <= GUI_PANES_MAX; i++) {
        pane = (g->focus + i) % GUI_PANES_MAX;
        if (g->panes[pane].used && g->panes[pane].frame == g->frame) {
            FocusSet(g, pane);
            break;
        }
    }
    g->cmdline_focus = false;
    g->dirty |= GUI_DIRTY_CMDLINE;
}

static U0 CmdlineFocus(class GuiState *g, Bool on)
{
    g->cmdline_focus = on;
    g->dirty |= GUI_DIRTY_CMDLINE;
}

// Keep only the latest motion between buttons or keys. A full client queue
// must not leave a pen down, even if the pointer leaves the window.
static I32 capture_port;

static Bool PostInput(class Pane *p, U32 event)
{
    KMessage msg;

    msg.type = event;
    msg.size = 0;
    return MsgSend(p->events, &msg, NULL) != KERR_BUSY;
}

static U0 FlushPointer(class Pane *p)
{
    if (p->motion && PostInput(p, p->motion)) {
        p->motion = 0;
    }
    if (p->release && !p->motion && PostInput(p, p->release)) {
        p->release = 0;
    }
}

static U0 PaneInput(class Pane *p, U32 event)
{
    if (p->kind != PANE_SHARED) {
        ConPush(p->console, event);
    } else if (event >> 24 == ROUTE_MOTION) {
        if (!p->release) {
            p->motion = event;
        }
    } else {
        FlushPointer(p);
        if (!p->release && !p->motion && PostInput(p, event) &&
            event >> 24 == ROUTE_BUTTON && (event & 255) == ROUTE_LEFT && (event & ROUTE_PRESSED)) {
            capture_port = p->events;
        }
    }
}

static U0 EndStroke(class GuiState *g, U32 event)
{
    for (I32 i = 0; i < GUI_PANES_MAX; i++) {
        class Pane *p = &g->panes[i];
        if (p->used && p->kind == PANE_SHARED && p->events == capture_port) {
            p->release = event;
            FlushPointer(p);
            break;
        }
    }
    capture_port = 0;
}

static U0 RouteToPane(class GuiState *g, U32 event)
{
    if (g->focus < 0) {
        return;
    }
    class Pane *p = &g->panes[g->focus];
    if (event >> 24 == ROUTE_CHAR && p->used && p->scroll) {
        ScrollTo(p, 0);
    }
    PaneInput(p, event);
    if (g->bench) {
        BenchKey();
    }
}

#include "scroll_input.HC"

// Releases during a full-screen claim went to the other console.
static U0 ResetCapture(class GuiState *g)
{
    if (capture_port) {
        EndStroke(g, (ROUTE_BUTTON << 24) | ROUTE_LEFT);
    }
    scroll_drag = NULL;
    scroll_pressed = false;
    shift_left = false;
    shift_right = false;
    scroll_keys = 0;
}

static U0 RouteKey(class GuiState *g, U32 event)
{
    U32 key = event & 0xFFFFu;
    Bool pressed = (event & ROUTE_PRESSED) != 0;

#ifdef GUI_V2
    if (key == 66u) { // F9
        if (pressed) {
            DeskToggle(g);
        }
        return;
    }
#endif
    if (ScrollKey(g, key, pressed)) {
        return;
    }
    if (key == ROUTE_F10 || key == ROUTE_F11 || key == ROUTE_F12) {
        if (pressed && key == ROUTE_F10) {
            CmdlineFocus(g, true);
        } else if (pressed && key == ROUTE_F11) {
            FocusNext(g);
        } else if (pressed) {
            FrameNext(g);
        }
    } else if (pressed ? g->cmdline_focus : CmdlineHolds(g, event)) {
        CmdlineKey(g, event);
    } else {
        RouteToPane(g, event);
    }
}
// The divider of subtree n within ROUTE_GRAB pixels of x, y, or -1.
static I32 DividerIn(class GuiState *g, I32 n, I32 x, I32 y)
{
    class GuiNode *node = &g->nodes[n];
    I32 at;
    I32 found;

    if (node->kind == NODE_PANE) {
        return -1;
    }
    if (node->kind == NODE_COLUMNS) {
        at = (node->x + node->first) * GUI_CELL_W;
        found = x >= at - ROUTE_GRAB && x < at + ROUTE_GRAB && y >= node->y * GUI_CELL_H &&
                y < (node->y + node->h) * GUI_CELL_H;
    } else {
        at = (node->y + node->first) * GUI_CELL_H;
        found = y >= at - ROUTE_GRAB && y < at + ROUTE_GRAB && x >= node->x * GUI_CELL_W &&
                x < (node->x + node->w) * GUI_CELL_W;
    }
    if (found) {
        return n;
    }
    found = DividerIn(g, node->a, x, y);
    return found >= 0 ? found : DividerIn(g, node->b, x, y);
}

// The shown frame's divider at the pointer position x, y (pixels), or -1.
static I32 DividerAt(class GuiState *g, I32 x, I32 y)
{
    I32 root = g->frames[g->frame].root;

    return root < 0 ? -1 : DividerIn(g, root, x, y);
}

// The shown frame's pane under x, y (pixels), or -1.
static I32 PaneAt(class GuiState *g, I32 x, I32 y)
{
    class Pane *p;
    I32 i;
#ifdef GUI_V2
    if (ON_DESK(g)) {
        return DeskHit(g);
    }
#endif

    for (i = 0; i < GUI_PANES_MAX; i++) {
        p = &g->panes[i];
        if (p->used && p->frame == g->frame && x >= p->x && x < p->x + p->w && y >= p->y &&
            y < p->y + p->h) {
            return i;
        }
    }
    return -1;
}

// A left press at the pointer: the frame bar, the command line, a divider, then a pane.
static U0 RoutePress(class GuiState *g)
{
    I32 row = g->pointer_y / GUI_CELL_H;
    I32 hit;

    if (row == GUI_BAR_ROW) {
        hit = ChromeBarFrame(g, g->pointer_x);
        if (hit >= 0) {
            FrameSwitch(g, g->frames[hit].name);
        } else if (LogoHit(g, g->pointer_x)) {
            LaunchLogo(g);
        }
        return;
    }
    if (row == GUI_CMDLINE_ROW) {
        CmdlineFocus(g, true);
        return;
    }
    g->drag = DividerAt(g, g->pointer_x, g->pointer_y);
    g->drag_at = -1;
    hit = g->drag < 0 ? PaneAt(g, g->pointer_x, g->pointer_y) : -1;
    if (hit >= 0) {
        if (hit != g->focus) {
            FocusSet(g, hit);
        }
        if (g->cmdline_focus) {
            CmdlineFocus(g, false);
        }
    }
}

// Forwards a pointer event over a pixel or scene pane's body to its console, motion in pixels
// from the body's top left.
static U0 RouteToPixels(class GuiState *g, U32 event)
{
    I32 pane = PaneAt(g, g->pointer_x, g->pointer_y);
    class Pane *p = pane >= 0 ? &g->panes[pane] : NULL;
    I32 top;

    if (p == NULL || p->kind == PANE_TEXT || g->pointer_y < p->y + GUI_CELL_H) {
        return;
    }
    top = p->y + GUI_CELL_H;
    if (event >> 24 == ROUTE_MOTION) {
        event = (ROUTE_MOTION << 24) | ((g->pointer_y - top) << 10) | (g->pointer_x - p->x);
    }
    PaneInput(p, event);
}

// Pointer motion and buttons. A drag moves its divider once a frame (RouteFrame) and at the
// release, so a burst of motion resizes the consoles once.
static U0 RoutePointer(class GuiState *g, U32 event)
{
    I32 vertical;
#ifdef GUI_V2
    // A released capture can expose a title action without further motion.
    if (CompactDisplay() && (capture_port || scroll_drag) && event == ((ROUTE_BUTTON << 24) | ROUTE_LEFT)) {
        compact_present = true;
    }
#endif
    if (ScrollPointer(g, event)) {
        return;
    }
#ifdef GUI_V2
    if (ON_DESK(g) && DeskPointer(g, event)) {
        return;
    }
#endif

    if (event >> 24 == ROUTE_MOTION) {
        g->pointer_x = event & 0x3FFu;
        g->pointer_y = (event >> 10) & 0x3FFu;
        g->dirty |= GUI_DIRTY_POINTER;
        if (g->drag >= 0) {
            vertical = g->nodes[g->drag].kind == NODE_COLUMNS;
            g->drag_at = vertical ? g->pointer_x : g->pointer_y;
        } else {
            RouteToPixels(g, event);
        }
        return;
    }
    if ((event & 0xFFu) != ROUTE_LEFT) {
        if (g->drag < 0) {
            RouteToPixels(g, event);
        }
        return;
    }
    if (event & ROUTE_PRESSED) {
        RoutePress(g);
        if (g->drag < 0) {
            RouteToPixels(g, event);
        }
        return;
    }
    if (capture_port) {
        EndStroke(g, event);
    } else if (g->drag < 0) {
        RouteToPixels(g, event);
    }
    RouteFrame(g);
    g->drag = -1;
}

// One event from console 1.
static U0 RouteEvent(class GuiState *g, U32 event)
{
    U32 type = event >> 24;

#ifdef GUI_V2
    // The MiSTer mouse always reports 640 x 480 absolute positions.
    // Map the endpoints before either capture or ordinary hit testing.
    if (CompactDisplay() && event >> 24 == ROUTE_MOTION) {
        U32 x = ((event & 1023) * 1023 + 319) / 639;
        U32 y = (((event >> 10) & 1023) * 767 + 239) / 479;
        event = (ROUTE_MOTION << 24) | (y << 10) | x;
    }
#endif
    if (type == ROUTE_GRAPHICS || (type == ROUTE_CHAR && g->asking > 0)) {
        FullscreenEvent(g, event);
    } else if (g->lent) {
        return;
#ifdef GUI_V2
    } else if (MenuEvent(g, event) || (ON_DESK(g) && (DragEscape(g, event) || InspectEvent(g, event)))) {
        return;
#endif
    } else if (type == ROUTE_KEY) {
        RouteKey(g, event);
    } else if (type == ROUTE_CHAR && g->cmdline_focus) {
        CmdlineChar(g, event & 0x1FFFFFu);
    } else if (type == ROUTE_CHAR) {
        RouteToPane(g, event);
    } else if (type == ROUTE_MOTION || type == ROUTE_BUTTON) {
        RoutePointer(g, event);
    }
}

// After a frame's events: a divider being dragged moves to where the pointer took it.
static U0 RouteFrame(class GuiState *g)
{
    for (I32 i = 0; i < GUI_PANES_MAX; i++) {
        class Pane *p = &g->panes[i];
        if (p->used && p->kind == PANE_SHARED) {
            FlushPointer(p);
        }
    }
#ifdef GUI_V2
    if (ON_DESK(g)) {
        DeskDrag(g);
    }
#endif
    if (g->drag >= 0 && g->drag_at >= 0) {
        PaneResize(g, g->drag, g->drag_at);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
