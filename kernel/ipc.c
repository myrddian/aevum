/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "ipc.h"

#include <string.h>

/* Ports are single-reader FIFOs. Only the slot indices move when a sender is killed.
 * A blocked call has its own reply buffer, independent of the server's queue capacity.
 * All changes to ports and calls are under kernel_lock. */
typedef struct Port {
    Task *owner;
    int32_t id;
    char name[PORT_NAME_SIZE];
    bool waiting;
    uint32_t count, callers;
    uint8_t order[PORT_DEPTH];
    KMessage messages[PORT_DEPTH];
} Port;

typedef struct Call {
    Port *port;
    uint32_t token;
    bool delivered;
    KMessage reply;
} Call;

static Port ports[PORT_CAPACITY];
static Call calls[TASK_CAPACITY];
static uint32_t next_port = 1;
static uint32_t open_ports;

/* Capture names before locking. A scan may stop at the very last byte of RAM. */
static bool read_name(const char *name, char *copy)
{
    uint32_t address = (uint32_t)name;
    if (address == 0 || address >= RAM_END) {
        return false;
    }
    for (uint32_t i = 0; i < PORT_NAME_SIZE && i < RAM_END - address; i++) {
        copy[i] = name[i];
        if (copy[i] == 0) {
            return i != 0;
        }
    }
    return false;
}

static Port *lookup(int32_t id)
{
    Port *p = &ports[(uint32_t)id % PORT_CAPACITY];
    return id > 0 && p->id == id ? p : NULL;
}

/* The protected exit vector already excludes interrupts. Never dequeue
 * or sleep here. Invalid handles take the ordinary error path. */
bool ipc_poll_empty(int32_t id)
{
    Port *p = lookup(id);

    return p && p->owner == sched_current() && !p->count;
}

static int32_t named(const char *name)
{
    for (uint32_t i = 0; i < PORT_CAPACITY; i++) {
        if (ports[i].id && strcmp(ports[i].name, name) == 0) {
            return ports[i].id;
        }
        if (i % 4 == 3) {
            kernel_window();
        }
    }
    return KERR_NOT_FOUND;
}

int32_t PortFind(const char *name)
{
    char copy[PORT_NAME_SIZE];
    if (!read_name(name, copy)) {
        return KERR_INVALID;
    }
    kernel_lock();
    int32_t result = named(copy);
    kernel_unlock();
    return result;
}

int32_t PortCreate(const char *name)
{
    char copy[PORT_NAME_SIZE] = {0};
    if (name && !read_name(name, copy)) {
        return KERR_INVALID;
    }
    kernel_lock();
    if (name && named(copy) > 0) {
        kernel_unlock();
        return KERR_EXISTS;
    }
    for (uint32_t i = 0; i < PORT_CAPACITY; i++) {
        Port *p = &ports[i];
        if (p->id == 0 && next_port <= 0x7fffffffu / PORT_CAPACITY) {
            p->id = (int32_t)(next_port++ * PORT_CAPACITY + i);
            p->owner = sched_current();
            open_ports++;
            strcpy(p->name, copy);
            for (uint32_t j = 0; j < PORT_DEPTH; j++) {
                p->order[j] = j;
            }
            int32_t id = p->id;
            kernel_unlock();
            return id;
        }
    }
    kernel_unlock();
    return KERR_NO_SPACE;
}

static void remove_slot(Port *p, uint32_t index)
{
    uint8_t slot = p->order[index];
    p->count--;
    for (uint32_t i = index; i < p->count; i++) {
        p->order[i] = p->order[i + 1];
    }
    p->order[p->count] = slot;
}

/* A call completes exactly once. Port closure clears delivered before waking the client.
 * The client copies its own result after resuming, even if the server has since exited. */
static void complete(Call *call, uint32_t id, bool replied)
{
    call->port->callers--;
    call->port = NULL;
    call->delivered = replied;
    sched_ready(task_get(id));
}

static void close_port(Port *p)
{
    for (uint32_t i = 0; p->callers && i < TASK_CAPACITY; i++) {
        if (calls[i].port == p) {
            complete(&calls[i], i, false);
        }
        if (i % 8 == 7) {
            kernel_window();
        }
    }
    open_ports--;
    p->id = 0;
    p->owner = NULL;
    p->count = 0;
    p->waiting = false;
}

int32_t PortClose(int32_t port)
{
    kernel_lock();
    Port *p = lookup(port);
    if (!p || p->owner != sched_current()) {
        kernel_unlock();
        return KERR_INVALID;
    }
    close_port(p);
    sched_preempt();
    kernel_unlock();
    return 0;
}

static bool buffer(const KMessage *message)
{
    uint32_t address = (uint32_t)message;
    return address != 0 && !(address & 3u) && address < RAM_END &&
           sizeof(KMessage) <= RAM_END - address;
}

/* Never trust a sender-supplied identity, reply token or trailing payload. */
static void fill(KMessage *dst, const KMessage *src, uint32_t token)
{
    dst->sender = sched_current()->entry->id;
    dst->token = token;
    dst->type = src->type;
    dst->size = src->size;
    memcpy(dst->data, src->data, dst->size);
    memset(dst->data + dst->size, 0, MSG_BYTES - dst->size);
}

/* Each task can wait on one server. Follow only synchronous IPC edges. */
static bool cycle(Port *p, Task *self)
{
    uint32_t hops = 0;
    while (p) {
        if (p->owner == self) {
            return true;
        }
        p = calls[p->owner->entry->id].port;
        if (++hops % 16 == 0) {
            kernel_window();
        }
    }
    return false;
}

static int32_t send(Port *p, const KMessage *request, KMessage *reply)
{
    Task *self = sched_current();
    uint32_t id = self->entry->id;
    Call *call = &calls[id];
    if (!p) {
        return KERR_NOT_FOUND;
    }
    if (p->count == PORT_DEPTH || (reply && (!sched_can_block_locked() || cycle(p, self)))) {
        return KERR_BUSY;
    }
    if (reply) {
        if (call->token > 0xffffffffu - TASK_CAPACITY) {
            return KERR_NO_SPACE;
        }
        call->token = call->token ? call->token + TASK_CAPACITY : TASK_CAPACITY + id;
        call->port = p;
        call->delivered = false;
        p->callers++;
    }
    fill(&p->messages[p->order[p->count]], request, reply ? call->token : 0);
    p->count++;
    if (p->waiting) {
        p->waiting = false;
        sched_ready(p->owner);
    }
    if (!reply) {
        sched_preempt();
        return 0;
    }
    self->entry->state = TASK_BLOCKED;
    Schedule();
    if (!call->delivered) {
        return KERR_NOT_FOUND;
    }
    *reply = call->reply;
    return 0;
}

int32_t MsgSend(int32_t port, const KMessage *request, KMessage *reply)
{
    if (!buffer(request) || (reply && !buffer(reply))) {
        return KERR_INVALID;
    }
    kernel_lock();
    int32_t result = request->size > MSG_BYTES ? KERR_INVALID : send(lookup(port), request, reply);
    kernel_unlock();
    return result;
}

int32_t MsgReceive(int32_t port, KMessage *out, int32_t wait)
{
    if (!buffer(out) || (wait != MSG_WAIT && wait != MSG_POLL)) {
        return KERR_INVALID;
    }
    kernel_lock();
    Port *p = lookup(port);
    Task *self = sched_current();
    if (!p || p->owner != self) {
        kernel_unlock();
        return KERR_INVALID;
    }
    /* A caller can die after waking this reader but before its next time slice. */
    while (!p->count) {
        if (wait == MSG_POLL || !sched_can_block_locked()) {
            kernel_unlock();
            return KERR_BUSY;
        }
        p->waiting = true;
        self->entry->state = TASK_BLOCKED;
        Schedule();
    }
    *out = p->messages[p->order[0]];
    remove_slot(p, 0);
    if (out->token) {
        calls[out->sender].delivered = true;
    }
    kernel_unlock();
    return 0;
}

int32_t MsgReply(uint32_t token, const KMessage *reply)
{
    if (!token || !buffer(reply)) {
        return KERR_INVALID;
    }
    kernel_lock();
    uint32_t id = token % TASK_CAPACITY;
    Call *call = &calls[id];
    if (reply->size > MSG_BYTES || !call->port || call->token != token || !call->delivered ||
        call->port->owner != sched_current()) {
        kernel_unlock();
        return KERR_INVALID;
    }
    fill(&call->reply, reply, 0);
    complete(call, id, true);
    sched_preempt();
    kernel_unlock();
    return 0;
}

/* Called before the task's slot or heap can be reused. A posted message is already
 * independent of its sender. A synchronous request still belongs to the blocked call. */
void ipc_task_end(Task *task)
{
    if (!open_ports) {
        return;
    }
    kernel_window();
    Call *call = &calls[task->entry->id];
    Port *p = call->port;
    if (p) {
        if (!call->delivered) {
            for (uint32_t i = 0; i < p->count; i++) {
                if (p->messages[p->order[i]].token == call->token) {
                    remove_slot(p, i);
                    break;
                }
            }
        }
        p->callers--;
        call->port = NULL;
    }
    for (uint32_t i = 0; i < PORT_CAPACITY; i++) {
        if (ports[i].owner == task) {
            close_port(&ports[i]);
            kernel_window();
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
