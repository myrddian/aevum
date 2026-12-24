/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "files.h"

/* The desktop starts the programs, as it knows the window limit and TERM. It is asked over desktop.v1. */

#define TRIES 20
#define TRY_MS 25

static int32_t request(int32_t port, uint32_t action, DesktopFile *f)
{
    int32_t handle = ShmCreate(sizeof(*f));
    int32_t result = KERR_INVALID;

    if (handle < 0) {
        return handle;
    }
    DesktopFile *shared = ShmMap(handle, 0, sizeof(*f));
    if (shared) {
        KMessage msg;
        memcpy(shared, f, sizeof(*f));
        msg.type = action;
        msg.size = sizeof(handle);
        memcpy(msg.data, &handle, sizeof(handle));
        result = MsgSend(port, &msg, &msg);
        if (result == 0) {
            result = (int32_t)msg.type;
        }
        if (result == 0) {
            memcpy(f, shared, sizeof(*f));
        }
    }
    ShmClose(handle);
    return result;
}

static int32_t ask(uint32_t action, DesktopFile *f)
{
    int32_t port = PortFind(DESKTOP_PORT);
    int32_t result = port < 0 ? port : KERR_BUSY;

    for (int32_t i = 0; i < TRIES && result == KERR_BUSY; i++) {
        if (i > 0) {
            TaskSleep(TRY_MS);
        }
        result = request(port, action, f);
    }
    return result;
}

int32_t desk_launch(const char *path, uint32_t how)
{
    static DesktopFile f;

    memset(&f, 0, sizeof(f));
    strcpy(f.path, path);
    f.how = how;
    return ask(DESKTOP_LAUNCH, &f);
}

int32_t desk_where(DesktopFile *out)
{
    memset(out, 0, sizeof(*out));
    int32_t status = ask(DESKTOP_WHERE, out);
    out->path[sizeof(out->path) - 1] = '\0';
    out->home[sizeof(out->home) - 1] = '\0';
    return status;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
