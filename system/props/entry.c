/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "props.h"

#define TRIES 20
#define TRY_MS 25

static int32_t request(int32_t port, uint32_t action, DesktopEntry *e)
{
    int32_t handle = ShmCreate(sizeof(*e));
    int32_t result = KERR_INVALID;

    if (handle < 0) {
        return handle;
    }
    DesktopEntry *shared = ShmMap(handle, 0, sizeof(*e));
    if (shared) {
        KMessage msg;
        memcpy(shared, e, sizeof(*e));
        msg.type = action;
        msg.size = sizeof(handle);
        memcpy(msg.data, &handle, sizeof(handle));
        result = MsgSend(port, &msg, &msg);
        if (result == 0) {
            result = (int32_t)msg.type;
        }
        if (result == 0) {
            memcpy(e, shared, sizeof(*e));
        }
    }
    ShmClose(handle);
    return result;
}

int32_t props_request(uint32_t action, DesktopEntry *e)
{
    int32_t port = PortFind(DESKTOP_PORT);
    int32_t result = port < 0 ? port : KERR_BUSY;

    /* Reading is asked again every second anyway. */
    int32_t tries = action == DESKTOP_READ ? 1 : TRIES;
    for (int32_t i = 0; i < tries && result == KERR_BUSY; i++) {
        if (i > 0) {
            TaskSleep(TRY_MS);
        }
        result = request(port, action, e);
    }
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
