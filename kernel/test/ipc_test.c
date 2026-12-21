/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "test.h"

/* The test task and each worker are peers. A yield lets a worker reach a blocking call. */
static volatile int32_t inbox;
static volatile int32_t client_port;
static volatile uint32_t pending;

static bool queue_checks(int32_t port)
{
    KMessage in = {0};
    KMessage out = {0};
    in.sender = 999;
    in.token = 444;
    in.size = MSG_BYTES + 1;
    if (MsgSend(port, &in, NULL) != KERR_INVALID || MsgReceive(port, &out, MSG_POLL) != KERR_BUSY ||
        MsgReceive(port, &out, 2) != KERR_INVALID || MsgSend(port, NULL, NULL) != KERR_INVALID ||
        MsgSend(port, (KMessage *)(RAM_END - 4), NULL) != KERR_INVALID ||
        MsgReceive(port, (KMessage *)1, MSG_WAIT) != KERR_INVALID) {
        return false;
    }
    in.size = MSG_BYTES;
    if (MsgSend(port, &in, &out) != KERR_BUSY) {
        return false;
    }
    for (uint32_t i = 0; i < PORT_DEPTH; i++) {
        in.type = i;
        in.data[MSG_BYTES - 1] = 7 + i;
        if (MsgSend(port, &in, NULL) != 0) {
            return false;
        }
    }
    if (MsgSend(port, &in, NULL) != KERR_BUSY) {
        return false;
    }
    for (uint32_t i = 0; i < PORT_DEPTH; i++) {
        if (MsgReceive(port, &out, MSG_POLL) != 0 || out.type != i || out.token != 0 ||
            out.sender != (uint32_t)TaskId() || out.size != MSG_BYTES ||
            out.data[MSG_BYTES - 1] != 7 + i) {
            return false;
        }
    }
    in.size = 0;
    return MsgSend(port, &in, NULL) == 0 && MsgReceive(port, &out, MSG_WAIT) == 0 &&
           out.data[MSG_BYTES - 1] == 0 && MsgReply(out.token, &in) == KERR_INVALID;
}

bool test_ports(void)
{
    int32_t ports[PORT_CAPACITY];
    KMessage msg = {0};
    if (PortFind(NULL) != KERR_INVALID || PortCreate("") != KERR_INVALID ||
        PortCreate("1234567890123456") != KERR_INVALID || PortFind("echo") != KERR_NOT_FOUND) {
        return false;
    }
    ports[0] = PortCreate("echo");
    bool ok = ports[0] > 0 && PortFind("echo") == ports[0] && PortCreate("echo") == KERR_EXISTS &&
              queue_checks(ports[0]);
    for (uint32_t i = 1; i < PORT_CAPACITY; i++) {
        ports[i] = PortCreate(NULL);
        ok = ok && ports[i] > 0;
    }
    ok = ok && PortCreate(NULL) == KERR_NO_SPACE && PortClose(ports[0]) == 0;
    int32_t replacement = PortCreate("echo");
    ok = ok && replacement > 0 && replacement != ports[0] &&
         MsgSend(ports[0], &msg, NULL) == KERR_NOT_FOUND && PortClose(ports[0]) == KERR_INVALID;
    PortClose(replacement);
    for (uint32_t i = 1; i < PORT_CAPACITY; i++) {
        PortClose(ports[i]);
    }
    return ok;
}

static void wrong_owner(void)
{
    KMessage message = {0};
    int32_t port = PortFind("reply");
    if (port != inbox || PortClose(port) != KERR_INVALID ||
        MsgReceive(port, &message, MSG_POLL) != KERR_INVALID ||
        MsgReply(pending, &message) != KERR_INVALID) {
        TaskExit(1);
    }
}

static void client(void)
{
    KMessage request = {0};
    KMessage reply = {0};
    request.type = 7;
    request.size = 1;
    request.data[0] = 42;
    client_port = PortCreate(NULL);
    int32_t rc = MsgSend(PortFind("reply"), &request, &reply);
    if (rc == 0 && (reply.token || reply.type != 8 || reply.size != 1 || reply.data[0] != 43)) {
        TaskExit(9);
    }
    TaskExit(rc);
}

static int32_t spawn(void (*fn)(void))
{
    return TaskSpawnFn(fn, "ipc", TASK_SYSTEM, 0);
}

bool test_ipc_reply(void)
{
    inbox = PortCreate("reply");
    int32_t id = spawn(client);
    KMessage msg = {0};
    if (id <= 0 || MsgReceive(inbox, &msg, MSG_WAIT) || msg.sender != (uint32_t)id || !msg.token ||
        msg.type != 7 || msg.size != 1 || msg.data[0] != 42) {
        return false;
    }
    pending = msg.token;
    int32_t other = spawn(wrong_owner);
    bool ok = other > 0 && TaskWait(other) == 0 && MsgSend(client_port, &msg, &msg) == KERR_BUSY;
    msg.type = 8;
    msg.data[0]++;
    msg.size = MSG_BYTES + 1;
    ok = ok && MsgReply(msg.token, &msg) == KERR_INVALID;
    msg.size = 1;
    int32_t result = MsgReply(msg.token, &msg);
    ok = ok && result == 0 && MsgReply(msg.token, &msg) == KERR_INVALID;
    PortClose(inbox);
    return ok && TaskWait(id) == 0;
}

static void numbered_client(void)
{
    KMessage msg = {0};
    msg.type = (uint32_t)TaskId();
    if (MsgSend(inbox, &msg, &msg) != 0 || msg.type != (uint32_t)TaskId() + 100) {
        TaskExit(1);
    }
}

/* Responses use the caller's slot. Even a full queue of unrelated posts cannot block them. */
bool test_ipc_backlog(void)
{
    KMessage first;
    KMessage second;
    KMessage post = {0};
    inbox = PortCreate(NULL);
    int32_t a = spawn(numbered_client);
    if (a <= 0 || MsgReceive(inbox, &first, MSG_WAIT) != 0) {
        return false;
    }
    int32_t b = spawn(numbered_client);
    if (b <= 0 || MsgReceive(inbox, &second, MSG_WAIT) != 0) {
        return false;
    }
    for (uint32_t i = 0; i < PORT_DEPTH; i++) {
        if (MsgSend(inbox, &post, NULL) != 0) {
            return false;
        }
    }
    first.type += 100;
    second.type += 100;
    bool ok = MsgReply(second.token, &second) == 0 && MsgReply(first.token, &first) == 0;
    ok = ok && MsgSend(inbox, &post, NULL) == KERR_BUSY;
    PortClose(inbox);
    return ok && TaskWait(a) == 0 && TaskWait(b) == 0;
}

bool test_ipc_cancel(void)
{
    KMessage msg = {0};
    inbox = PortCreate("reply");
    int32_t first = spawn(client);
    TaskYield();
    bool ok = first > 0 && TaskKill(first) == 0 && MsgReceive(inbox, &msg, MSG_POLL) == KERR_BUSY;
    int32_t second = spawn(client);
    if (second <= 0 || MsgReceive(inbox, &msg, MSG_WAIT) || TaskKill(second)) {
        return false;
    }
    uint32_t stale = msg.token;
    int32_t third = spawn(client);
    if (third <= 0 || MsgReceive(inbox, &msg, MSG_WAIT)) {
        return false;
    }
    ok = ok && stale != msg.token && MsgReply(stale, &msg) == KERR_INVALID;
    int32_t fourth = spawn(client);
    TaskYield();
    PortClose(inbox);
    return ok && TaskWait(third) == KERR_NOT_FOUND && TaskWait(fourth) == KERR_NOT_FOUND;
}

static void server(void)
{
    KMessage msg;
    inbox = PortCreate("server");
    if (MsgReceive(inbox, &msg, MSG_WAIT) != 0) {
        TaskExit(2);
    }
    /* Exit with the request unanswered. */
}

/* Preemption can return us to the test before the server has opened its port. */
static bool server_waiting(int32_t id)
{
    KTaskInfo info;
    for (uint32_t i = 0; i < 8; i++) {
        if (id <= 0 || TaskInfo(id, &info) != 0) {
            return false;
        }
        if (info.state == TASK_BLOCKED) {
            return inbox > 0 && PortFind("server") == inbox;
        }
        TaskYield();
    }
    return false;
}

bool test_ipc_exit(void)
{
    KMessage msg = {0};
    int32_t id = spawn(server);
    if (!server_waiting(id) || MsgSend(inbox, &msg, &msg) != KERR_NOT_FOUND ||
        TaskWait(id) != 0 || PortFind("server") != KERR_NOT_FOUND) {
        return false;
    }
    id = spawn(server);
    return server_waiting(id) && TaskKill(id) == 0 && PortFind("server") == KERR_NOT_FOUND;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
