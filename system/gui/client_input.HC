/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Input for pixel windows, whose clients read it from an event port of eight words. Motion is
// coalesced to the latest position, and the release that ends a captured stroke is kept until it
// is posted. Every other word (keys, characters, buttons, menu commands, close requests and focus
// changes) is posted in order: once the port is full it waits in the window's backlog of
// PANE_BACKLOG words, which each frame flushes, oldest first, as the client drains the port. A word
// that finds the backlog full is dropped. A motion or release still waiting when an ordered word
// comes goes into the backlog before it, so the client sees them in the order they happened.

// Keep only the latest motion between buttons or keys. A full client queue
// must not leave a pen down, even if the pointer leaves the window.
static I32 capture_port;
// The task of the pixel window whose port got this turn's last word but motion, for InputFollow
// (follow.HC).
static I32 follow_task;

static Bool PostInput(class Pane *p, U32 event)
{
    KMessage msg;

    msg.type = event;
    msg.size = 0;
    return MsgSend(p->events, &msg, NULL) != KERR_BUSY;
}

// Posts word after any that wait. Returns false when the backlog is full and word is dropped.
static Bool PostOrdered(class Pane *p, U32 word)
{
    if (!p->backlog_count && PostInput(p, word)) {
        return true;
    }
    if (p->backlog_count >= PANE_BACKLOG) {
        return false;
    }
    p->backlog[(p->backlog_head + p->backlog_count) % PANE_BACKLOG] = word;
    p->backlog_count++;
    return true;
}

// Posts what waits: the backlog in order, then the latest motion, then a captured release.
static U0 FlushPointer(class Pane *p)
{
    while (p->backlog_count && PostInput(p, p->backlog[p->backlog_head])) {
        p->backlog_head = (p->backlog_head + 1) % PANE_BACKLOG;
        p->backlog_count--;
    }
    if (p->backlog_count) {
        return;
    }
    if (p->motion && PostInput(p, p->motion)) {
        p->motion = 0;
    }
    if (p->release && !p->motion && PostInput(p, p->release)) {
        p->release = 0;
    }
}

// Puts a waiting motion and release in the backlog, so that a word posted next follows them.
// Returns false when the backlog had no room for them.
static Bool PointerQueued(class Pane *p)
{
    if (p->motion && PostOrdered(p, p->motion)) {
        p->motion = 0;
    }
    if (p->release && !p->motion && PostOrdered(p, p->release)) {
        p->release = 0;
    }
    return !p->motion && !p->release;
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
        Bool posted = PointerQueued(p) && PostOrdered(p, event);
        if (posted && !p->backlog_count) {
            follow_task = p->task; // the word reached the port, not the backlog
        }
        if (posted && event >> 24 == ROUTE_BUTTON && (event & 255) == ROUTE_LEFT && (event & ROUTE_PRESSED)) {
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

// Tells a pixel window that it gained or lost the keyboard, so that a client can forget the keys
// it holds down, whose releases now go elsewhere.
static U0 FocusPost(class GuiState *g, I32 pane, Bool gained)
{
    class Pane *p = pane >= 0 ? &g->panes[pane] : NULL;

    if (p && p->used && p->kind == PANE_SHARED && p->events > 0) {
        PostOrdered(p, GUI_EVENT_FOCUS | gained);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
