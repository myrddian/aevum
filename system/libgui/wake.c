/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "protocol.h"

/* A window's waits (spec/abi/libgui-v1.md, "Using the library"): a program can block on its window's
 * port until the GUI posts an input word, and another of its threads can wake it there, for what
 * the GUI does not post, such as a change of a console the program shows. */

int32_t gui_wake(GuiWindow *w)
{
    KMessage msg = {0};

    if (!w || !w->base) {
        return KERR_INVALID;
    }
    return MsgSend(w->events, &msg, NULL);
}

/* As gui_poll, but wait blocks until a message arrives, and an empty post from any task that is not
 * the GUI, as gui_wake sends, is 0 rather than KERR_INVALID. Ports do not authenticate senders. */
int32_t gui_receive(GuiWindow *w, uint32_t *event, bool wait)
{
    KMessage msg;

    if (!w || !w->base || !event) {
        return KERR_INVALID;
    }
    if (*(volatile uint32_t *)w->base != 0) {
        return KERR_NOT_FOUND;
    }
    int32_t result = MsgReceive(w->events, &msg, wait ? MSG_WAIT : MSG_POLL);
    if (result == KERR_BUSY) {
        return PortFind(GUI_SERVICE) == w->service ? 0 : KERR_NOT_FOUND;
    }
    if (result < 0) {
        return result;
    }
    if (msg.sender == w->server && !msg.token && !msg.size) {
        *event = msg.type;
        return 1;
    }
    if (msg.token) {
        msg.type = (uint32_t)KERR_INVALID;
        msg.size = 0;
        MsgReply(msg.token, &msg);
        return KERR_INVALID;
    }
    return msg.sender != w->server && !msg.size ? 0 : KERR_INVALID;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
