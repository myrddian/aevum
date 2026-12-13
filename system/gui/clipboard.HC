/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Only the directory crosses the service port. Retain one shared snapshot until
// a fully validated replacement arrives. The GUI never interprets format data.
static GuiClipOffer clipboard;

static I32 ClipSet(class GuiState *g, KMessage *msg)
{
    GuiClipOffer next;
    U32 bytes = 0;
    U32 i;
    U32 j;
    I32 previous = clipboard.handle;

    memcpy(&next, msg->data, sizeof(next));
    if (next.handle <= 0 || next.handle == previous || !next.count || next.count > GUI_CLIP_MAX) {
        return KERR_INVALID;
    }
    // ShmMap retains once per task. Never alias a pane's image or control record.
    for (i = 0; i < GUI_PANES_MAX; i++) {
        if (g->panes[i].used && (g->panes[i].shared_id == next.handle ||
                                g->panes[i].control == next.handle)) {
            return KERR_INVALID;
        }
    }
    for (i = 0; i < next.count; i++) {
        if (!next.formats[i].type || !next.formats[i].size ||
            next.formats[i].size > SHM_MAX_BYTES - bytes) {
            return KERR_INVALID;
        }
        for (j = 0; j < i; j++) {
            if (next.formats[i].type == next.formats[j].type) {
                return KERR_INVALID;
            }
        }
        bytes += next.formats[i].size;
    }
    if (ShmMap(next.handle, 0, bytes) == NULL) {
        return KERR_INVALID;
    }
    clipboard = next;
    if (previous) {
        ShmClose(previous);
    }
    return 0;
}

static I32 ClipGet(KMessage *msg)
{
    KSharedRange range;
    U32 type;
    U32 i;

    memcpy(&type, msg->data, sizeof(type));
    if (!type) {
        return KERR_INVALID;
    }
    range.handle = clipboard.handle;
    range.offset = 0;
    for (i = 0; i < clipboard.count; i++) {
        if (clipboard.formats[i].type == type) {
            range.size = clipboard.formats[i].size;
            msg->size = sizeof(range);
            memcpy(msg->data, &range, sizeof(range));
            return 0;
        }
        range.offset += clipboard.formats[i].size;
    }
    return KERR_NOT_FOUND;
}

static I32 ClipRequest(class GuiState *g, KMessage *msg)
{
    U32 bytes = msg->size;

    msg->size = 0;
    if (msg->type == GUI_CLIP_SET && bytes == sizeof(GuiClipOffer)) {
        return ClipSet(g, msg);
    }
    if (msg->type == GUI_CLIP_GET && bytes == sizeof(U32)) {
        return ClipGet(msg);
    }
    if (msg->type == GUI_CLIP_LIST && bytes == 0) {
        msg->size = clipboard.count * sizeof(GuiClipFormat);
        memcpy(msg->data, clipboard.formats, msg->size);
        return 0;
    }
    if (msg->type == GUI_CLIP_CLEAR && bytes == 0) {
        if (clipboard.handle) {
            ShmClose(clipboard.handle);
            memset(&clipboard, 0, sizeof(clipboard));
        }
        return 0;
    }
    return KERR_INVALID;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
