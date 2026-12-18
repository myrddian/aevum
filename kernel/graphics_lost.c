/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "graphics_locks.h"

#include "gfx_device.h"
#include "graphics_lend.h"

#include <cons32_gfx2.h>

/* Device LOST (spec/abi/kernel-v15.md#device-lost, a prototype of ADR 0070 decision 3). After a
 * severe fault the device resets its engines and sets GFX_STATUS bit 11 until software writes
 * GFX_CONTROL with LOST_ACK. The kernel looks at every vertical blank and whenever a library
 * reads GraphicsEpoch, so a library's next guarded span sees the change. It acknowledges with
 * STOP and ONCE, the state a bind frame leaves, empties the page tracker and raises the epoch as
 * for a change of owner: the owner keeps the screen, every LIBG2 call returns LOST until
 * g2_restore and LIBGFX replays its history. A device without LOST, such as the emulator's,
 * never sets the bit, and the look is one register read. */

/* Called with interrupts off or on, with or without the lock; it takes neither, but turns
 * interrupts off around the acknowledgement so the change is one span. */
void graphics_lost_poll(void)
{
    if (!gfx_device_v2 || (*CONS32_GFX2_STATUS & CONS32_GFX2_LOST) == 0) {
        return;
    }
    uint32_t enabled = __builtin_rdctx(7);

    __builtin_di();
    if ((*CONS32_GFX2_STATUS & CONS32_GFX2_LOST) != 0) {
        *CONS32_GFX2_CONTROL = CONS32_GFX2_STOP | CONS32_GFX2_ONCE | CONS32_GFX2_LOST_ACK;
        graphics_locks_empty();
        graphics_locks_count_lost();
        graphics_epoch_bump();
    }
    if (enabled != 0) {
        __builtin_ei();
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
