/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <kernel.h>
#include <string.h>

/* Run a separate instance through the loader. Discover the service through a well-known port name.
 */
#define ROUNDS 128u
#define DIRECT 1000u
#define COPY 1001u
#define LARGE_BYTES 65536u

/* Both paths validate the range on every handoff. The copy path stages the same
 * buffer in private RAM before reading it. Neither path parses a command stream. */
static bool consume(KMessage *msg)
{
    static uint32_t scratch[LARGE_BYTES / 4];
    KSharedRange range;
    if (msg->size != sizeof range) {
        return false;
    }
    memcpy(&range, msg->data, sizeof range);
    if ((range.offset | range.size) & 3u || range.size < 8 || range.size > LARGE_BYTES) {
        return false;
    }
    uint32_t *data = ShmMap(range.handle, range.offset, range.size);
    if (!data) {
        return false;
    }
    if (msg->type == COPY) {
        memcpy(scratch, data, range.size);
        data = scratch;
    }
    msg->type = data[0] + data[range.size / 4 - 1];
    msg->size = 0;
    return true;
}

static int32_t echo(void)
{
    int32_t port = PortCreate(NULL);
    int32_t parent = PortFind("ipc.bench");
    KMessage msg = {0};
    msg.type = (uint32_t)port;
    if (port <= 0 || parent <= 0 || MsgSend(parent, &msg, NULL)) {
        return 1;
    }
    for (;;) {
        if (MsgReceive(port, &msg, MSG_WAIT)) {
            return 2;
        }
        if (msg.token == 0) {
            return PortClose(port);
        }
        if (msg.type == DIRECT || msg.type == COPY) {
            if (!consume(&msg)) {
                return 4;
            }
        } else {
            msg.type++;
        }
        if (MsgReply(msg.token, &msg)) {
            return 3;
        }
    }
}

static bool run(int32_t port, uint32_t server, uint32_t bytes)
{
    KMessage ping = {0};
    KMessage pong;
    ping.size = bytes;
    for (uint32_t i = 0; i < bytes; i++) {
        ping.data[i] = i + 1;
    }
    uint32_t start = TimeEdges();
    for (uint32_t i = 0; i < ROUNDS; i++) {
        ping.type = i;
        if (MsgSend(port, &ping, &pong) || pong.sender != server || pong.type != i + 1 ||
            pong.token || pong.size != bytes) {
            return false;
        }
    }
    uint32_t elapsed = TimeEdges() - start;
    if (memcmp(ping.data, pong.data, bytes)) {
        return false;
    }
    Print("IPC %u bytes %u edges per round trip\n", bytes, elapsed / ROUNDS);
    return true;
}

static bool handoffs(int32_t port, uint32_t server, int32_t handle, uint32_t bytes, uint32_t mode)
{
    uint32_t *base = ShmMap(handle, 0, bytes * 2);
    if (!base) {
        return false;
    }
    KMessage ping = {0};
    KMessage pong;
    KSharedRange range;
    range.handle = handle;
    range.size = bytes;
    ping.type = mode;
    ping.size = sizeof range;
    uint32_t start = TimeEdges();
    for (uint32_t i = 0; i < ROUNDS; i++) {
        range.offset = (i & 1u) * bytes;
        uint32_t *data = base + range.offset / 4;
        data[0] = i;
        data[bytes / 4 - 1] = i + 7;
        memcpy(ping.data, &range, sizeof range);
        if (MsgSend(port, &ping, &pong) || pong.sender != server || pong.token || pong.size ||
            pong.type != 2 * i + 7) {
            return false;
        }
    }
    uint32_t elapsed = TimeEdges() - start;
    Print("IPC %s %u bytes %u edges per round trip\n", mode == DIRECT ? "shared" : "copy", bytes,
          elapsed / ROUNDS);
    return true;
}

static bool bulk(int32_t port, uint32_t server)
{
    int32_t handle = ShmCreate(2 * LARGE_BYTES);
    if (handle <= 0) {
        return false;
    }
    bool ok = handoffs(port, server, handle, 4096, DIRECT) &&
              handoffs(port, server, handle, 4096, COPY) &&
              handoffs(port, server, handle, LARGE_BYTES, DIRECT) &&
              handoffs(port, server, handle, LARGE_BYTES, COPY);
    return ShmClose(handle) == 0 && ok;
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "echo")) {
        return echo();
    }
    int32_t ready = PortCreate("ipc.bench");
    if (ready <= 0) {
        return 1;
    }
    int32_t server = TaskRunWith("/WORK/IPC", "echo", TASK_INTERACTIVE, 0);
    KMessage hello;
    if (server <= 0 || MsgReceive(ready, &hello, MSG_WAIT) || hello.sender != (uint32_t)server ||
        hello.token || PortClose(ready)) {
        return 2;
    }
    int32_t port = (int32_t)hello.type;
    if (!run(port, server, 0) || !run(port, server, MSG_BYTES) || !bulk(port, server) ||
        MsgSend(port, &hello, NULL)) {
        TaskKill(server);
        return 3;
    }
    return TaskWait(server);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
