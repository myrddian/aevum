/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "protocol.h"

/* The GUI's class registry. The GUI answers each call from memory. A reply that carries records is
 * written to a shared range the call makes for it and releases again. */

static int32_t exchange(KMessage *msg)
{
    int32_t service = PortFind(GUI_SERVICE);
    if (service < 0) {
        return service;
    }
    int32_t result = MsgSend(service, msg, msg);
    return result ? result : (int32_t)msg->type;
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
        *error = KERR_NOT_FOUND;
    }
    return base;
}

int32_t gui_class_list(GuiClassInfo *out, int32_t capacity)
{
    KMessage msg = {0};
    KSharedRange range;
    int32_t result;
    const void *records = range_make(&range, GUI_CLASSES_MAX * sizeof(GuiClassInfo), &result);

    if (!records) {
        return result;
    }
    msg.type = GUI_CLASS_LIST;
    msg.size = sizeof range;
    memcpy(msg.data, &range, sizeof range);
    result = exchange(&msg);
    if (result > (int32_t)GUI_CLASSES_MAX) {
        result = KERR_INVALID;
    } else if (result > 0 && out) {
        if (result > capacity) {
            result = KERR_NO_SPACE;
        } else {
            memcpy(out, records, (uint32_t)result * sizeof(GuiClassInfo));
        }
    }
    ShmClose(range.handle);
    return result;
}

int32_t gui_class_find(const char *name, GuiClassInfo *out)
{
    KMessage msg = {0};
    GuiClassFind wanted = {0};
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
    msg.type = GUI_CLASS_FIND;
    msg.size = sizeof wanted;
    memcpy(msg.data, &wanted, sizeof wanted);
    result = exchange(&msg);
    if (!result) {
        memcpy(out, record, sizeof *out);
    }
    ShmClose(wanted.out.handle);
    return result;
}

int32_t gui_class_rescan(void)
{
    KMessage msg = {0};
    msg.type = GUI_CLASS_RESCAN;
    return exchange(&msg);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
