/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// /BIN/OBJSERV, the object server (spec/abi/objects-v1.md, docs/object-server-design.md). The kernel
// starts it beside the session, from SERVICE= in /SYS/BOOT.CFG, and restarts it when it ends. It holds
// the class registry: it scans /SYS/CLASSES (class_scan.HC), then creates the port objects.v1 and
// answers from memory. It never waits for another program. A rescan runs on a thread (rescan.HC), and
// the programs that watch the list are told of each change (watch.HC). It draws nothing and prints
// only what is wrong, on console 1.
#include <aevum.h>
#include "../libobj/protocol.h"

static ObjClassTable class_tables[2];
static ObjClassTable *classes = &class_tables[0]; // the one in use; a rescan fills the other
static I32 service_port;

static U0 Answer(U32 token, I32 result)
{
    KMessage msg;

    memset(&msg, 0, sizeof(msg));
    msg.type = result;
    MsgReply(token, &msg); // an error means that the caller has gone
}

// Copies bytes into a request's range, which must be of exactly that size. Returns whether it did. A map
// that fails for want of memory can keep the hold it took, so the range is closed then too. The server
// holds no other range, so that closes nothing else.
static Bool RangeFill(KSharedRange *range, U0 *from, U32 bytes)
{
    U8 *out;

    if (range->size != bytes) {
        return false;
    }
    out = ShmMap(range->handle, range->offset, bytes);
    if (out) {
        memcpy(out, from, bytes);
    }
    ShmClose(range->handle);
    return out != NULL;
}

#include "class_file.HC"
#include "class_scan.HC"
#include "watch.HC"
#include "rescan.HC"

// The records, zeroes after them. Returns their number.
static I32 ClassList(KMessage *msg)
{
    KSharedRange range;

    if (msg->size != sizeof(range)) {
        return KERR_INVALID;
    }
    memcpy(&range, msg->data, sizeof(range));
    return RangeFill(&range, classes->classes, sizeof(classes->classes)) ? classes->count : KERR_INVALID;
}

// The record of the class called name, or NULL.
static ObjClassInfo *ClassFind(U8 *name)
{
    I32 i;

    for (i = 0; i < classes->count; i++) {
        if (strcmp(classes->classes[i].name, name) == 0) {
            return &classes->classes[i];
        }
    }
    return NULL;
}

static I32 ClassLookup(KMessage *msg)
{
    ObjClassFind wanted;
    ObjClassInfo *found;

    if (msg->size != sizeof(wanted)) {
        return KERR_INVALID;
    }
    memcpy(&wanted, msg->data, sizeof(wanted));
    if (wanted.out.size != sizeof(ObjClassInfo) || !memchr(wanted.name, 0, sizeof(wanted.name))) {
        return KERR_INVALID;
    }
    found = ClassFind(wanted.name);
    if (found == NULL) {
        return KERR_NOT_FOUND;
    }
    return RangeFill(&wanted.out, found, sizeof(ObjClassInfo)) ? 0 : KERR_INVALID;
}

// A request that its sender waits on. A rescan is answered later, unless it is refused.
static U0 Call(KMessage *msg)
{
    I32 result = KERR_INVALID;

    if (msg->type == OBJ_CLASS_LIST) {
        result = ClassList(msg);
    } else if (msg->type == OBJ_CLASS_FIND) {
        result = ClassLookup(msg);
    } else if (msg->type == OBJ_CLASS_RESCAN && msg->size == 0) {
        result = RescanAsk(msg->token);
        if (result == 0) {
            return;
        }
    }
    Answer(msg->token, result);
}

// A message that nobody waits on.
static U0 Post(KMessage *msg)
{
    if (msg->type == OBJ_CLASS_RESCAN && msg->size == 0) {
        RescanAsk(0);
    } else if (msg->type == OBJ_CLASS_WATCH) {
        WatchAsk(msg);
    }
}

I32 main()
{
    KMessage msg;

#ifdef OBJSERV_SCAN_BENCH // the build that make bench-classes times (tests/gui/scan_bench.HC)
    U32 began = TimeEdges();
#endif
    ClassesScan(classes);
#ifdef OBJSERV_SCAN_BENCH
    "OBJSERV scan %u\n", TimeEdges() - began;
#endif
    classes->generation = 1;
    service_port = PortCreate(OBJ_SERVICE); // only now, so no caller sees half a registry
    if (service_port == KERR_EXISTS) {
        "OBJSERV: %s is taken\n", OBJ_SERVICE;
        return 1;
    }
    if (service_port < 0) {
        "OBJSERV: no port, error %d\n", service_port;
        return 1;
    }
    while (true) {
        if (MsgReceive(service_port, &msg, rescan_thread || WatchesDue() ? MSG_POLL : MSG_WAIT) != 0) {
            TaskSleep(10); // a scan runs, or a watcher's port was full
        } else if (msg.token) {
            Call(&msg);
        } else {
            Post(&msg);
        }
        if (rescan_thread) {
            RescanCheck();
        }
        WatchesPost();
    }
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
