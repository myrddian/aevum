/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <string.h>

#include "class_probe.h"
#include "protocol.h"

/* The class probe's verbs that test the desktop as a client of the object server (class_probe.c lists
 * them). */

#define GUI "gui.v1"

/* The desktop's retired class requests, 16 and 19 to 21, as they were once well formed. */
static void refuse_gui(void)
{
    KSharedRange range = {0, 0, 32 * 24};
    ObjClassFind wanted = {{0, 0, sizeof(ObjClassInfo)}, "sprite"};

    range.handle = ShmCreate(OBJ_CLASSES_MAX * sizeof(ObjClassInfo));
    if (range.handle <= 0) {
        Print("FAIL create\n");
        return;
    }
    expect("retired_16", send(GUI, 16, &range, sizeof range) == KERR_INVALID);
    range.size = OBJ_CLASSES_MAX * sizeof(ObjClassInfo);
    expect("retired_19", send(GUI, 19, &range, sizeof range) == KERR_INVALID);
    wanted.out.handle = range.handle;
    expect("retired_20", send(GUI, 20, &wanted, sizeof wanted) == KERR_INVALID);
    expect("retired_21", send(GUI, 21, &range, 0) == KERR_INVALID);
    ShmClose(range.handle);
}

/* Waits up to 10 seconds for a watch request on port. Returns whether one came. */
bool asked(int32_t port, ObjClassWatch *watch)
{
    KMessage msg;

    for (int32_t i = 0; i < 1000; i++) {
        if (MsgReceive(port, &msg, MSG_POLL) == 0) {
            memcpy(watch, msg.data, sizeof *watch);
            return msg.type == OBJ_CLASS_WATCH && !msg.token && msg.size == sizeof *watch &&
                   watch->out.size == sizeof(ObjClassTable);
        }
        TaskSleep(10);
    }
    return false;
}

/* Fills the range handle with count classes and a problem, none of whose strings end. */
static void unended(int32_t handle, uint32_t count)
{
    ObjClassTable *table = ShmMap(handle, 0, sizeof *table);

    if (!table) {
        Print("FAIL map\n");
        return;
    }
    memset(table, 'A', sizeof *table);
    memset(table->problem, 'P', sizeof table->problem);
    table->generation = 7;
    table->count = count;
}

/* Events that answer nothing. The last carries a list, in a range of the probe's own. */
static void unasked(int32_t gui)
{
    int32_t none = 0;
    int32_t own = ShmCreate(sizeof(ObjClassTable));

    unended(own, 2);
    post(gui, OBJ_EVENT_TABLE, "", 0);
    post(gui, OBJ_EVENT_TABLE, &none, sizeof none);
    post(gui, OBJ_EVENT_CHANGED, &own, sizeof own);
    post(gui, OBJ_EVENT_TABLE, &own, sizeof own);
    TaskSleep(200);
    ShmClose(own);
}

/* Answers the watch request with one class. Returns whether the desktop then let its range go. */
bool answer(const ObjClassWatch *watch)
{
    unended(watch->out.handle, 1);
    ShmClose(watch->out.handle);
    post(watch->port, OBJ_EVENT_TABLE, &watch->out.handle, sizeof watch->out.handle);
    TaskSleep(200);
    return !ShmMap(watch->out.handle, 0, 1);
}

/* A list of too many classes is no answer, so the desktop gives its range up and asks again. A change
 * makes it ask once more, and it is given the list it has. */
static void pose(void)
{
    ObjClassWatch first;
    ObjClassWatch second;
    ObjClassWatch third;
    int32_t port = PortCreate(OBJ_SERVICE);

    if (port < 0 || !asked(port, &first)) {
        Print("FAIL pose %d\n", port);
        return;
    }
    unasked(first.port);
    unended(first.out.handle, OBJ_CLASSES_MAX + 1);
    ShmClose(first.out.handle);
    post(first.port, OBJ_EVENT_TABLE, &first.out.handle, sizeof first.out.handle);
    expect("asks_again", asked(port, &second) && second.out.handle != first.out.handle);
    expect("range_given_up", !ShmMap(first.out.handle, 0, 1));
    expect("range_closed", answer(&second));
    post(second.port, OBJ_EVENT_CHANGED, "", 0);
    expect("asks_after_change", asked(port, &third));
    expect("range_closed_again", answer(&third));
}

/* Waits up to milliseconds for nobody to hold the range handle. Returns whether that came. */
static bool let_go(int32_t handle, int32_t milliseconds)
{
    for (int32_t i = 0; i < milliseconds / 10; i++) {
        if (!ShmMap(handle, 0, 1)) {
            return true;
        }
        ShmClose(handle);
        TaskSleep(10);
    }
    return false;
}

/* The desktop was refreshed while there was no server. The port is full for some of its turns, so it
 * has to post the rescan and the watch request again. Then the port closes with that request open. A
 * turn that comes while the port is still being filled finds room, so the check says EARLY and has to be
 * made again. */
static void late(void)
{
    ObjClassWatch watch = {0};
    KMessage msg;
    bool full = true;
    int32_t rescans = 0;
    int32_t port = PortCreate(OBJ_SERVICE);

    for (int32_t i = 0; i < (int32_t)PORT_DEPTH; i++) {
        if (post(port, 1, "", 0) != 0 && port > 0) {
            PortClose(port);
            Print("EARLY\n");
            return;
        }
    }
    TaskSleep(2500);
    for (int32_t i = 0; i < (int32_t)PORT_DEPTH; i++) {
        full = MsgReceive(port, &msg, MSG_POLL) == 0 && msg.type == 1 && full;
    }
    expect("port_was_full", full);
    for (int32_t i = 0; i < 150 && !watch.port; i++) {
        if (MsgReceive(port, &msg, MSG_POLL)) {
            TaskSleep(10);
        } else if (msg.type == OBJ_CLASS_RESCAN && !msg.token && msg.size == 0) {
            rescans++;
        } else if (msg.type == OBJ_CLASS_WATCH) {
            memcpy(&watch, msg.data, sizeof watch);
        }
    }
    PortClose(port);
    expect("rescan_was_kept", rescans == 1);
    expect("asks_once_there_is_room", watch.port > 0);
    expect("range_freed_with_the_port", watch.port > 0 && let_go(watch.out.handle, 2500));
}

static void ranges(void)
{
    int32_t handles[SHM_CAPACITY];
    int32_t count = 0;

    while (count < (int32_t)SHM_CAPACITY && (handles[count] = ShmCreate(1)) > 0) {
        count++;
    }
    for (int32_t i = 0; i < count; i++) {
        ShmClose(handles[i]);
    }
    Print("RANGES %d\n", count);
}

void serve_gui(const char *verb)
{
    if (!strcmp(verb, "gui")) {
        refuse_gui();
    } else if (!strcmp(verb, "pose")) {
        pose();
    } else if (!strcmp(verb, "late")) {
        late();
    } else if (!strcmp(verb, "handles")) {
        handles();
    } else if (!strcmp(verb, "ranges")) {
        ranges();
    } else {
        Print("FAIL verb %s\n", verb);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
