/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

static int32_t port(const uint32_t *a, bool create)
{
    char name[PORT_NAME_SIZE + 1];

    if (create && !a[0]) {
        return PortCreate(NULL);
    }
    if ((uint32_t)user_string_in(name, a[0], sizeof name) >= sizeof name) {
        return KERR_INVALID;
    }
    return create ? PortCreate(name) : PortFind(name);
}

static int32_t create_port(const uint32_t *a)
{
    return port(a, true);
}

static int32_t find_port(const uint32_t *a)
{
    return port(a, false);
}

static int32_t send(const uint32_t *a)
{
    KMessage req;
    KMessage reply = {0};
    int32_t result;

    if (user_copy_in(&req, a[1], sizeof req) || (a[2] && user_check(a[2], sizeof reply, true))) {
        return KERR_FAULT;
    }
    result = MsgSend(a[0], &req, a[2] ? &reply : NULL);
    if (result >= 0 && a[2] && user_copy_out(a[2], &reply, sizeof reply)) {
        return KERR_FAULT;
    }
    return result;
}

static int32_t receive(const uint32_t *a)
{
    KMessage msg;
    int32_t result;

    if (user_check(a[1], sizeof msg, true)) {
        return KERR_FAULT;
    }
    result = MsgReceive(a[0], &msg, a[2]);
    return result == 0 ? user_copy_out(a[1], &msg, sizeof msg) : result;
}

static int32_t respond(const uint32_t *a)
{
    KMessage msg;

    return user_copy_in(&msg, a[1], sizeof msg) ? KERR_FAULT : MsgReply(a[0], &msg);
}

static int32_t create(const uint32_t *a)
{
    return ShmCreate(a[0]);
}

static uint32_t shared_va(uint32_t handle)
{
    return 0x30000000u + (handle % SHM_CAPACITY) * SHM_MAX_BYTES;
}

static int32_t map(const uint32_t *a)
{
    uint32_t pa = (uint32_t)ShmMap(a[0], a[1], a[2]);
    uint32_t va = shared_va(a[0]) + a[1];

    if (!pa || !protected_view(va, pa, a[2], PTE_W)) {
        return 0;
    }
    return va;
}

static int32_t close(const uint32_t *a)
{
    int32_t result;

    kernel_lock();
    result = ShmClose(a[0]);
    if (!result) {
        protected_unmap(protected_current(), shared_va(a[0]), SHM_MAX_BYTES);
    }
    kernel_unlock();
    return result;
}

const PService protected_ipc_services[] = {
    { &PortCreate, 1, false, false, &create_port },
    { &PortFind, 1, false, false, &find_port },
    { &MsgSend, 3, false, false, &send },
    { &MsgReceive, 3, false, false, &receive },
    { &MsgReply, 2, false, false, &respond },
    { &ShmCreate, 1, false, false, &create },
    { &ShmMap, 3, false, false, &map },
    { &ShmClose, 1, false, false, &close },
};

const uint32_t protected_ipc_count = sizeof protected_ipc_services / sizeof protected_ipc_services[0];

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
