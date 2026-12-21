/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "protocol.h"

/* A successful publish means the service has already retained the new pages. */
static int32_t exchange(KMessage *msg)
{
    int32_t service = PortFind(GUI_SERVICE);
    if (service < 0) {
        return service;
    }
    int32_t result = MsgSend(service, msg, msg);
    return result ? result : (int32_t)msg->type;
}

int32_t gui_clip_copy(const GuiClipPart *parts, uint32_t count)
{
    GuiClipOffer offer = {0};
    KMessage msg = {0};
    uint32_t bytes = 0;
    if (!parts || !count || count > GUI_CLIP_MAX) {
        return KERR_INVALID;
    }
    for (uint32_t i = 0; i < count; i++) {
        const GuiClipPart *p = &parts[i];
        if (!p->type || !p->data || !p->size || p->size > SHM_MAX_BYTES - bytes) {
            return KERR_INVALID;
        }
        for (uint32_t j = 0; j < i; j++) {
            if (p->type == parts[j].type) {
                return KERR_INVALID;
            }
        }
        offer.formats[i].type = p->type;
        offer.formats[i].size = p->size;
        bytes += p->size;
    }
    offer.count = count;
    offer.handle = ShmCreate(bytes);
    if (offer.handle < 0) {
        return offer.handle;
    }
    uint8_t *dst = ShmMap(offer.handle, 0, bytes);
    if (!dst) {
        ShmClose(offer.handle);
        return KERR_NOT_FOUND;
    }
    for (uint32_t i = 0; i < count; i++) {
        memcpy(dst, parts[i].data, offer.formats[i].size);
        dst += offer.formats[i].size;
    }
    msg.type = GUI_CLIP_SET;
    msg.size = sizeof offer;
    memcpy(msg.data, &offer, sizeof offer);
    int32_t result = exchange(&msg);
    ShmClose(offer.handle);
    return result;
}

int32_t gui_clip_list(GuiClipFormat *formats, uint32_t capacity)
{
    KMessage msg = {0};
    msg.type = GUI_CLIP_LIST;
    int32_t result = exchange(&msg);
    if (result) {
        return result;
    }
    uint32_t count = msg.size / sizeof(GuiClipFormat);
    if (count > GUI_CLIP_MAX || msg.size != count * sizeof(GuiClipFormat)) {
        return KERR_INVALID;
    }
    if (formats) {
        if (count > capacity) {
            return KERR_NO_SPACE;
        }
        memcpy(formats, msg.data, msg.size);
    }
    return (int32_t)count;
}

/* Asks the GUI where the type's representation lies: 0 with *range set, or the error. */
static int32_t clip_get(uint32_t type, KSharedRange *range)
{
    KMessage msg = {0};
    msg.type = GUI_CLIP_GET;
    msg.size = sizeof type;
    memcpy(msg.data, &type, sizeof type);
    int32_t result = exchange(&msg);
    if (result) {
        return result;
    }
    if (msg.size != sizeof *range) {
        return KERR_INVALID;
    }
    memcpy(range, msg.data, sizeof *range);
    return 0;
}

/* Copies the first bytes of range's representation to dst: the count. */
static int32_t clip_copy_out(const KSharedRange *range, void *dst, uint32_t bytes)
{
    const void *src = ShmMap(range->handle, range->offset, range->size);
    if (!src) {
        return KERR_BUSY; /* replaced between the reply and this task resuming */
    }
    memcpy(dst, src, bytes);
    ShmClose(range->handle);
    return (int32_t)bytes;
}

int32_t gui_clip_read(uint32_t type, void *dst, uint32_t capacity)
{
    KSharedRange range;
    int32_t result = clip_get(type, &range);
    if (result) {
        return result;
    }
    if (!dst) {
        return (int32_t)range.size;
    }
    if (capacity < range.size) {
        return KERR_NO_SPACE;
    }
    return clip_copy_out(&range, dst, range.size);
}

int32_t gui_clip_read_head(uint32_t type, void *dst, uint32_t capacity)
{
    KSharedRange range;
    if (!dst && capacity) {
        return KERR_INVALID;
    }
    int32_t result = clip_get(type, &range);
    if (result) {
        return result;
    }
    if (!capacity) {
        return 0;
    }
    return clip_copy_out(&range, dst, range.size < capacity ? range.size : capacity);
}

int32_t gui_clip_clear(void)
{
    KMessage msg = {0};
    msg.type = GUI_CLIP_CLEAR;
    return exchange(&msg);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
