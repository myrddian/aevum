/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "protocol.h"

/* A request a program makes once, such as an open. The desktop's queue holds PORT_DEPTH messages, fewer
 * than the windows that can draw at once, so a full one is waited out for a while. Draws and presents
 * are not sent this way: their callers keep what they hold and go on. Nor is what a program asks again
 * and again: it goes without until the next time, rather than leave its own events waiting. */
int32_t gui_ask(int32_t service, KMessage *msg)
{
    KMessage request = *msg;
    int32_t result = MsgSend(service, &request, msg);
    for (int32_t i = 0; result == KERR_BUSY && i < GUI_ASK_TRIES; i++) {
        TaskSleep(10);
        result = MsgSend(service, &request, msg);
    }
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
