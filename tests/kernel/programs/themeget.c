/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <kernel.h>
#include <stdint.h>
#include <string.h>

#include "cons32.h"
#include "../../../system/libgui/protocol.h"

/* Asks the desktop's gui.v1 service for its theme roles with GUI_THEME_GET and prints one line,
 * `THEME TAG` then the 16 role bytes in role order (ink, face, light, dark, bar, chip, pane,
 * pane_ink, select, select_ink, status, status_ink, error, go, stop, accent) and `stamp N`, for
 * tests/integration/gui/themes.sh. TAG is the first argument, so a test can tell two runs apart.
 * Returns the request's error, or 0. */

#define THEME_ROLES 16

int main(int argc, char **argv)
{
    KMessage msg;
    uint32_t stamp;
    int32_t service = PortFind(GUI_SERVICE);
    int32_t result;
    int i;

    if (service < 0) {
        return service;
    }
    memset(&msg, 0, sizeof msg);
    msg.type = GUI_THEME_GET;
    result = MsgSend(service, &msg, &msg);
    if (result == 0) {
        result = (int32_t)msg.type;
    }
    if (result == 0 && msg.size != THEME_ROLES + sizeof stamp) {
        result = KERR_INVALID;
    }
    if (result != 0) {
        return result;
    }
    Print("THEME %s", argc > 1 ? argv[1] : "-");
    for (i = 0; i < THEME_ROLES; i++) {
        Print(" %u", (uint32_t)msg.data[i]);
    }
    memcpy(&stamp, msg.data + THEME_ROLES, sizeof stamp);
    Print(" stamp %u\n", stamp);
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
