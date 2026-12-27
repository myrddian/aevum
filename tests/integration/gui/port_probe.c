/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <kernel.h>

/* Takes every kernel port that is left but one and holds them until it is killed (window_room.py). It
 * prints HELD, how many it has and how many the kernel has in all. */
int main(void)
{
    int32_t last = 0;
    int32_t held = 0;
    int32_t port;

    while ((port = PortCreate(0)) > 0) {
        last = port;
        held++;
    }
    if (held) {
        PortClose(last);
        held--;
    }
    Print("HELD %d of %d\n", held, PORT_CAPACITY);
    for (;;) {
        TaskSleep(1000);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
