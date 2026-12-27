/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "protocol.h"

int32_t libgui_exchange(KMessage *msg)
{
    int32_t service = PortFind(GUI_SERVICE);
    if (service < 0) {
        return service;
    }
    int32_t result = MsgSend(service, msg, msg);
    return result ? result : (int32_t)msg->type;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
