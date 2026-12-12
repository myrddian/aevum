/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <cons32_gfx.h>
#include <kernel.h>

/* Only the cost probe wraps the duel's wait. Read the active frame after STARTED,
 * before the next iteration can submit a new score or move a player. */
static Cons32DeviceStatus sample_start(uint32_t fence, uint32_t event, uint32_t timeout)
{
    static uint32_t count, least, most, first;
    Cons32GfxFrame frame;
    Cons32DeviceStatus status = gfx_frame_wait(fence, event, timeout);

    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    status = gfx_frame_status(&frame);
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    if (count == 0) {
        first = frame.cost;
    } else {
        if (count == 1 || frame.cost < least) {
            least = frame.cost;
        }
        if (frame.cost > most) {
            most = frame.cost;
        }
    }
    if (++count == 121) {
        Print("gb duel first %u next120 min %u max %u\n", first, least, most);
        Print("gb end 0\n");
    }
    return status;
}

#define gfx_frame_wait sample_start
#include "pitch.c"

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
