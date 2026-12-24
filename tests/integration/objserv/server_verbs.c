/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <string.h>

#include "class_probe.h"
#include "protocol.h"

/* The class probe's verbs that ask the object server for more than a client does (class_probe.c lists
 * them): malformed requests, requests while it scans or is gone, and watch requests. */

#define TASKS 64 /* the kernel's task table */
#define CROWD 12 /* more than the server has places for: one scan's caller and eight for the next */
#define WATCH_PLACES 4
#define GONE_WATCHERS (WATCH_PLACES + 1)
#define HOLD_TRIES 7

static int32_t counts[TASKS];

int32_t send(const char *port, uint32_t type, const void *data, uint32_t size)
{
    int32_t service = PortFind(port);
    KMessage msg = {0};
    int32_t result;

    msg.type = type;
    msg.size = size;
    memcpy(msg.data, data, size);
    result = service < 0 ? service : MsgSend(service, &msg, &msg);
    return result ? result : (int32_t)msg.type;
}

int32_t post(int32_t port, uint32_t type, const void *data, uint32_t size)
{
    KMessage msg = {0};

    msg.type = type;
    msg.size = size;
    memcpy(msg.data, data, size);
    return MsgSend(port, &msg, 0);
}

void expect(const char *name, bool passed)
{
    Print("%s %s\n", passed ? "PASS" : "FAIL", name);
}

static void refuse(void)
{
    uint32_t bytes = OBJ_CLASSES_MAX * sizeof(ObjClassInfo);
    KSharedRange range = {0, 0, 0};
    ObjClassFind wanted = {0};
    ObjClassWatch watch = {0};

    range.handle = ShmCreate(bytes);
    if (range.handle <= 0) {
        Print("FAIL create\n");
        return;
    }
    range.size = bytes - sizeof(ObjClassInfo);
    expect("list_size", send(OBJ_SERVICE, OBJ_CLASS_LIST, &range, sizeof range) == KERR_INVALID);
    wanted.out = range;
    wanted.out.size = sizeof(ObjClassInfo);
    memset(wanted.name, 'a', sizeof wanted.name);
    expect("find_unterminated", send(OBJ_SERVICE, OBJ_CLASS_FIND, &wanted, sizeof wanted) == KERR_INVALID);
    expect("rescan_payload", send(OBJ_SERVICE, OBJ_CLASS_RESCAN, &range, sizeof range) == KERR_INVALID);
    expect("watch_call", send(OBJ_SERVICE, OBJ_CLASS_WATCH, &watch, sizeof watch) == KERR_INVALID);
    expect("unknown_99", send(OBJ_SERVICE, 99, &range, 0) == KERR_INVALID);
    ShmClose(range.handle);
}

static void during(void)
{
    int32_t result = post(PortFind(OBJ_SERVICE), OBJ_CLASS_RESCAN, "", 0);

    if (result) {
        Print("FAIL post %d\n", result);
    }
    Print("COUNT %d\n", obj_class_list(0, 0));
}

static void overtake(void)
{
    post(PortFind(OBJ_SERVICE), OBJ_CLASS_RESCAN, "", 0);
    TaskSleep(40); /* the scan lists the folder first, then reads for far longer than this */
    if (add("mid", "MID.CLS", 0)) {
        Print("RESCAN %d\n", obj_class_rescan());
    }
}

static void one_of_crowd(void)
{
    counts[TaskId()] = obj_class_rescan();
}

static void crowd(void)
{
    int32_t threads[CROWD];

    for (int32_t i = 0; i < CROWD; i++) {
        threads[i] = TaskSpawnFn(&one_of_crowd, "crowd", TASK_INTERACTIVE, 0);
    }
    for (int32_t i = 0; i < CROWD; i++) {
        if (threads[i] < 0) {
            Print("FAIL thread %d\n", threads[i]);
            return;
        }
        TaskWait(threads[i]);
        if (counts[threads[i]] != counts[threads[0]]) {
            Print("FAIL crowd %d\n", counts[threads[i]]);
        }
    }
    Print("CROWD %d\n", counts[threads[0]]);
}

static void absent(void)
{
    ObjClassInfo info;

    for (int32_t i = 0; i < 2; i++) {
        uint32_t start = TimeMs();
        int32_t result = obj_class_find("sprite", &info);

        Print("FIND %d %s\n", result, TimeMs() - start > 1000 ? "waited" : "at once");
    }
}

static bool blocked(int32_t task)
{
    KTaskInfo info;

    return TaskInfo(task, &info) == 0 && info.state == TASK_BLOCKED;
}

/* Starts a copy of the probe that rescans. Returns it once it waits for the answer, which takes the
 * server far longer than the pause here. */
static int32_t waiting_rescan(void)
{
    int32_t argc;
    int32_t child = TaskRunWith(TaskArgv(&argc)[0], "rescan", TASK_INTERACTIVE, 0);

    for (int32_t i = 0; i < 100; i++) {
        if (blocked(child)) {
            TaskSleep(20);
            if (blocked(child)) {
                return child;
            }
        }
        TaskSleep(10);
    }
    Print("FAIL no waiting child %d\n", child);
    return child;
}

static void orphan(void)
{
    int32_t result = TaskKill(waiting_rescan());

    Print(result ? "FAIL orphan %d\n" : "ORPHANED\n", result);
}

/* Ends the first task called name, as the next OBJSERV, under a later id, is to live. */
static void kill_named(const char *name, const char *done)
{
    KTaskInfo info;

    for (int32_t id = 1; id < TASKS; id++) {
        if (TaskInfo(id, &info) == 0 && !strcmp(info.name, name)) {
            Print("%s\n", TaskKill(id) ? "FAIL kill" : done);
            return;
        }
    }
    Print("FAIL no task %s\n", name);
}

static void lose_scan(void)
{
    ObjClassInfo info;
    int32_t first = waiting_rescan();
    int32_t second = waiting_rescan();

    kill_named("scan", "LOST");
    expect("find_goes_on", obj_class_find("sprite", &info) == 0);
    TaskWait(first);
    TaskWait(second);
}

static void kill_server(bool as_child_waits)
{
    int32_t child = as_child_waits ? waiting_rescan() : 0;

    kill_named("OBJSERV", "KILLED");
    if (child) {
        TaskWait(child);
    }
}

/* Waits up to 2 seconds for an event on port and returns its type, or an error. */
static int32_t event(int32_t port, int32_t handle)
{
    KMessage msg;

    for (int32_t i = 0; i < 200; i++) {
        int32_t result = MsgReceive(port, &msg, MSG_POLL);

        if (!result) {
            bool valid = msg.type == OBJ_EVENT_TABLE ? msg.size == 4 && !memcmp(msg.data, &handle, 4) :
                         msg.size == 0;
            return valid ? (int32_t)msg.type : KERR_INVALID;
        }
        if (result != KERR_BUSY) {
            return result;
        }
        TaskSleep(10);
    }
    return KERR_BUSY;
}

/* Posts a watch request for port's events. Returns its range's handle, with *table its address. */
static int32_t watch_post(int32_t port, const ObjClassTable **table)
{
    ObjClassWatch watch = {0};

    watch.out.handle = ShmCreate(sizeof **table);
    watch.out.size = sizeof **table;
    watch.port = port;
    *table = ShmMap(watch.out.handle, 0, watch.out.size);
    if (!*table || post(PortFind(OBJ_SERVICE), OBJ_CLASS_WATCH, &watch, sizeof watch)) {
        Print("FAIL watch post\n");
    }
    return watch.out.handle;
}

static void table(void)
{
    const ObjClassTable *t;
    int32_t port = PortCreate(0);
    int32_t handle = watch_post(port, &t);

    if (event(port, handle) != OBJ_EVENT_TABLE) {
        Print("FAIL table event\n");
    } else {
        Print("TABLE %u %u %s\n", t->generation, t->count, t->problem);
    }
}

/* A watcher whose port is full gets its events once it reads. A rescan is reported once, after the
 * list it follows. Watchers that have gone give their places up. */
static void watch(void)
{
    const ObjClassTable *t;
    const ObjClassTable *next;
    int32_t port = PortCreate(0);
    int32_t handle;
    int32_t gone = 0;

    for (int32_t i = 0; i < (int32_t)PORT_DEPTH; i++) {
        post(port, 1, "", 0);
    }
    handle = watch_post(port, &t);
    obj_class_rescan();
    for (int32_t i = 0; i < (int32_t)PORT_DEPTH; i++) {
        if (event(port, 0) != 1) {
            Print("FAIL own post\n");
        }
    }
    expect("table_waits_for_room", event(port, handle) == OBJ_EVENT_TABLE);
    expect("change_follows", event(port, 0) == OBJ_EVENT_CHANGED);
    ShmClose(handle);
    handle = watch_post(port, &next);
    expect("watch_again", event(port, handle) == OBJ_EVENT_TABLE);
    obj_class_rescan();
    expect("told_once", event(port, 0) == OBJ_EVENT_CHANGED && event(port, 0) == KERR_BUSY);
    ShmClose(handle);
    for (int32_t i = 0; i < GONE_WATCHERS; i++) {
        int32_t other = PortCreate(0);

        handle = watch_post(other, &t);
        gone += event(other, handle) == OBJ_EVENT_TABLE;
        ShmClose(handle);
        PortClose(other);
    }
    expect("places_come_back", gone == GONE_WATCHERS);
}

/* Ends the server and asks the next one for all its places. Returns whether it got them: the desktop
 * looks for a new server once a second, and can come first. It then gives up what it got and waits,
 * a different time at each try, so that the tries do not keep step with the desktop's second. */
static bool took_places(int32_t try)
{
    const ObjClassTable *t;
    int32_t ports[WATCH_PLACES];
    int32_t handles[WATCH_PLACES];
    int32_t held = 0;

    kill_named("OBJSERV", "KILLED");
    while (PortFind(OBJ_SERVICE) < 0) {
        TaskSleep(10);
    }
    for (int32_t i = 0; i < WATCH_PLACES; i++) {
        ports[i] = PortCreate(0);
        handles[i] = watch_post(ports[i], &t);
    }
    for (int32_t i = 0; i < WATCH_PLACES; i++) {
        held += event(ports[i], handles[i]) == OBJ_EVENT_TABLE;
    }
    if (held == WATCH_PLACES) {
        return true;
    }
    for (int32_t i = 0; i < WATCH_PLACES; i++) {
        ShmClose(handles[i]);
        PortClose(ports[i]);
    }
    TaskSleep(370 + 130 * try);
    return false;
}

/* Holds all the places of a new server for 8 seconds and does not read its ports meanwhile. */
static void hold(void)
{
    bool held = false;

    for (int32_t i = 0; i < HOLD_TRIES && !held; i++) {
        held = took_places(i);
    }
    if (held) {
        TaskSleep(8000);
    }
    expect("places_held", held);
}

/* The verbs that ask the server for more than a client does. */
void serve(const char *verb, bool rescanning)
{
    if (!strcmp(verb, "during")) {
        during();
    } else if (!strcmp(verb, "overtake")) {
        overtake();
    } else if (!strcmp(verb, "crowd")) {
        crowd();
    } else if (!strcmp(verb, "absent")) {
        absent();
    } else if (!strcmp(verb, "kill")) {
        kill_server(rescanning);
    } else if (!strcmp(verb, "lose")) {
        lose_scan();
    } else if (!strcmp(verb, "orphan")) {
        orphan();
    } else if (!strcmp(verb, "table")) {
        table();
    } else if (!strcmp(verb, "watch")) {
        watch();
    } else if (!strcmp(verb, "hold")) {
        hold();
    } else if (!strcmp(verb, "refuse")) {
        refuse();
    } else {
        serve_gui(verb);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
