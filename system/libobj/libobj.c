/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "protocol.h"

/* The object server's client calls (spec/abi/objects-v1.md). A reply that carries records is written
 * to a shared range the call makes for it and releases again. */

#define RETRY_MS 20u
#define WAIT_MS 2000u

/* Sends msg to the object server and returns the reply's status. A server that is missing, as it is
 * for a moment when it restarts, or that takes no more requests now, is asked again for a while. A
 * program waits only once for a missing one: until a later call finds it, each looks once. */
static int32_t exchange(KMessage *msg)
{
    static bool missing;
    KMessage request = *msg;

    for (uint32_t waited = 0;; waited += RETRY_MS) {
        int32_t service = PortFind(OBJ_SERVICE);
        int32_t result = service;

        if (service >= 0) {
            missing = false;
            result = MsgSend(service, &request, msg);
            if (!result && (int32_t)msg->type != KERR_BUSY) {
                return (int32_t)msg->type;
            }
            result = result ? result : KERR_BUSY;
        }
        if (result != KERR_NOT_FOUND && result != KERR_BUSY) {
            return result;
        }
        if (missing || waited >= WAIT_MS) {
            missing = result == KERR_NOT_FOUND;
            return missing ? OBJ_NO_SERVER : KERR_BUSY;
        }
        TaskSleep(RETRY_MS);
    }
}

/* A fresh shared range of bytes, mapped: its address with *range set, or NULL with *error. */
static void *range_make(KSharedRange *range, uint32_t bytes, int32_t *error)
{
    void *base;

    range->handle = ShmCreate(bytes);
    range->offset = 0;
    range->size = bytes;
    if (range->handle < 0) {
        *error = range->handle;
        return NULL;
    }
    base = ShmMap(range->handle, 0, bytes);
    if (!base) {
        ShmClose(range->handle);
        *error = KERR_NO_SPACE;
    }
    return base;
}

int32_t obj_class_list(ObjClassInfo *out, int32_t capacity)
{
    KMessage msg = {0};
    KSharedRange range;
    int32_t result;
    const void *records = range_make(&range, OBJ_CLASSES_MAX * sizeof(ObjClassInfo), &result);

    if (!records) {
        return result;
    }
    msg.type = OBJ_CLASS_LIST;
    msg.size = sizeof range;
    memcpy(msg.data, &range, sizeof range);
    result = exchange(&msg);
    if (result > (int32_t)OBJ_CLASSES_MAX) {
        result = KERR_INVALID;
    } else if (result > 0 && out) {
        if (result > capacity) {
            result = KERR_NO_SPACE;
        } else {
            memcpy(out, records, (uint32_t)result * sizeof(ObjClassInfo));
        }
    }
    ShmClose(range.handle);
    return result;
}

int32_t obj_class_find(const char *name, ObjClassInfo *out)
{
    KMessage msg = {0};
    ObjClassFind wanted = {0};
    int32_t result;
    const void *record;

    if (!name || !out) {
        return KERR_INVALID;
    }
    if (strlen(name) >= sizeof wanted.name) {
        return KERR_NOT_FOUND; /* no class has so long a name */
    }
    strcpy(wanted.name, name);
    record = range_make(&wanted.out, sizeof *out, &result);
    if (!record) {
        return result;
    }
    msg.type = OBJ_CLASS_FIND;
    msg.size = sizeof wanted;
    memcpy(msg.data, &wanted, sizeof wanted);
    result = exchange(&msg);
    if (!result) {
        memcpy(out, record, sizeof *out);
    }
    ShmClose(wanted.out.handle);
    return result;
}

int32_t obj_class_rescan(void)
{
    KMessage msg = {0};
    msg.type = OBJ_CLASS_RESCAN;
    return exchange(&msg);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
