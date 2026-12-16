/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "internal.h"
#include <cons32_g2_driver.h>

Cons32DeviceStatus g2_driver_pp_check(uint32_t caps)
{
    Cons32DeviceStatus status;
    uint32_t enabled = g2_guard_begin(&status);
    if (status == CONS32_DEVICE_OK &&
        (!g2_state.single_raster || (*CONS32_GFX2_PP_CAPS & caps) != caps)) {
        status = CONS32_DEVICE_FAULT_UNAVAILABLE;
    }
    g2_guard_end(enabled);
    return status;
}

static Cons32DeviceStatus start(uint32_t *token)
{
    Cons32DeviceStatus status;
    uint32_t enabled = g2_guard_begin(&status);
    if (status == CONS32_DEVICE_OK &&
        (gfx2_slot_busy() || *CONS32_GFX2_JOB || CONS32_GFX2_FRAME_STATE(*CONS32_GFX2_STATUS))) {
        status = CONS32_DEVICE_BUSY;
    }
    if (status == CONS32_DEVICE_OK) {
        status = gfx2_uploads_drained();
    }
    if (status == CONS32_DEVICE_OK) {
        CONS32_GFX2_SLOT(GFX2_SLOT_FRAME)[GFX2_FRAME_FLAGS] = GFX2_FRAME_RASTER_VALID;
        *CONS32_GFX2_JOB = 1;
        *token = *CONS32_GFX2_JOB_TOKEN;
    }
    g2_guard_end(enabled);
    return status;
}

/* Each short guard rechecks the owner and epoch. Never poll with interrupts masked. */
Cons32DeviceStatus g2_driver_compute(uint32_t first, uint32_t bytes, uint8_t *out)
{
    uint32_t token;
    Cons32DeviceStatus status = start(&token);
    bool requested = false;
    while (status == CONS32_DEVICE_OK && bytes) {
        uint32_t enabled = g2_guard_begin(&status);
        if (status == CONS32_DEVICE_OK) {
            uint32_t state = *CONS32_GFX2_JOB;
            if (!state || token != *CONS32_GFX2_JOB_TOKEN) {
                status = CONS32_DEVICE_LOST;
            } else if (state == 3) {
                *CONS32_GFX2_JOB = 0;
                status = CONS32_DEVICE_REFUSED;
            } else if (state == 2 && !requested) {
                *CONS32_GFX2_JOB_FIRST = first;
                *CONS32_GFX2_JOB_LENGTH = bytes;
                *CONS32_GFX2_JOB_DOWNLOAD = token;
                requested = true;
            } else if (requested && *CONS32_GFX2_JOB_AVAILABLE) {
                uint32_t word = *CONS32_GFX2_JOB_DATA;
                for (uint32_t i = 0; i < 4 && bytes; i++) {
                    *out++ = (uint8_t)word;
                    word >>= 8;
                    bytes--;
                }
                if (!bytes) {
                    *CONS32_GFX2_JOB = 0;
                }
            }
        }
        g2_guard_end(enabled);
    }
    return status;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
