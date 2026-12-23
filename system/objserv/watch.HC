/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// Watchers: programs that are told when the class list changes. A watch request fills its range with the
// whole table and leaves its port here until that closes. Events are posts, and a full port is tried
// again later, so a watcher that does not read holds nobody up.

#define WATCHES_MAX 4

class Watch {
    I32 port;     // 0 for a free place
    I32 filled;   // still to be posted: OBJ_EVENT_TABLE with this handle, or 0
    Bool changed; // still to be posted, after it: OBJ_EVENT_CHANGED
};

static class Watch watches[WATCHES_MAX];

static Bool WatchesDue()
{
    I32 i;

    for (i = 0; i < WATCHES_MAX; i++) {
        if (watches[i].filled || watches[i].changed) {
            return true;
        }
    }
    return false;
}

// Posts an event with the handle, if there is one. Returns whether the port had room. One that has
// closed frees the place.
static Bool WatchPost(class Watch *w, U32 type, I32 handle)
{
    KMessage msg;
    I32 result;

    memset(&msg, 0, sizeof(msg));
    msg.type = type;
    if (handle) {
        msg.size = sizeof(handle);
        memcpy(msg.data, &handle, sizeof(handle));
    }
    result = MsgSend(w->port, &msg, NULL);
    if (result == KERR_NOT_FOUND) {
        memset(w, 0, sizeof(*w));
    }
    return result == 0;
}

static U0 WatchesPost()
{
    I32 i;
    class Watch *w;

    for (i = 0; i < WATCHES_MAX; i++) {
        w = &watches[i];
        if (w->filled && WatchPost(w, OBJ_EVENT_TABLE, w->filled)) {
            w->filled = 0;
        }
        if (w->changed && !w->filled && WatchPost(w, OBJ_EVENT_CHANGED, 0)) {
            w->changed = false;
        }
    }
}

static U0 WatchesChanged()
{
    I32 i;

    for (i = 0; i < WATCHES_MAX; i++) {
        watches[i].changed = watches[i].port != 0;
    }
}

// The place that port holds, or a free one for port 0. NULL when there is none.
static class Watch *WatchFind(I32 port)
{
    I32 i;

    for (i = 0; i < WATCHES_MAX; i++) {
        if (watches[i].port == port) {
            return &watches[i];
        }
    }
    return NULL;
}

// A place for port. A closed port is noticed only when something is posted to it, so when the places
// are all held each holder is told of a change: at worst one that is alive reads the same list again.
static class Watch *WatchPlace(I32 port)
{
    class Watch *w = WatchFind(port);

    if (w == NULL) {
        w = WatchFind(0);
    }
    if (w == NULL) {
        WatchesChanged();
        WatchesPost();
        w = WatchFind(0);
    }
    return w;
}

// A watch request. It is a post, so one that is malformed or finds no place is dropped.
static U0 WatchAsk(KMessage *msg)
{
    ObjClassWatch asked;
    class Watch *w;

    if (msg->size != sizeof(asked)) {
        return;
    }
    memcpy(&asked, msg->data, sizeof(asked));
    if (asked.port <= 0) {
        return;
    }
    w = WatchPlace(asked.port);
    if (w && RangeFill(&asked.out, classes, sizeof(*classes))) {
        w->port = asked.port;
        w->filled = asked.out.handle;
        w->changed = false; // the table just copied has it
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
