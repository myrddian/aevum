/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"
#include "../include/address_limit.h"

/* Guarded spans (spec/abi/libg2-v1.md#guarded-spans, design ruling V16). A lender keeps running
 * while its screen is lent, so every device write of the library is made with interrupts off
 * after a test that the session still holds the device. No borrow can land inside the span. */

uint32_t g2_epoch_now(void)
{
    return g2_state.graphics_epoch();
}

/* Call the v9 exports directly on the hot path. A call's task cannot change
 * during the call, so g2_submit tests it once (task_known). */
static Cons32DeviceStatus check_owner(bool epoch)
{
    if (g2_state.open && program_limit() == 0xF0000000u) {
        return DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_SESSION, g2_state.owner, g2_state.epoch, epoch);
    }
    if (!g2_state.open || (!g2_state.task_known && g2_state.owner != TaskId())) {
        return CONS32_DEVICE_INVALID;
    }
    if (g2_state.graphics_owned() != 1) {
        return CONS32_DEVICE_CONFLICT;
    }
    if (epoch && g2_state.graphics_epoch() != g2_state.epoch) {
        return CONS32_DEVICE_LOST;
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus g2_owned(void)
{
    return check_owner(false);
}

Cons32DeviceStatus g2_access(void)
{
    return check_owner(true);
}

uint32_t g2_guard_begin(Cons32DeviceStatus *status)
{
    if (g2_state.probe_before != NULL) {
        g2_state.probe_before();
    }
    uint32_t enabled = gfx_irq_save();

    *status = check_owner(true);
    if (g2_state.probe != NULL) {
        *status = g2_state.probe(*status);
    }
    return enabled;
}

/* The close's span tests ownership alone: the session ends whatever the epoch. */
uint32_t g2_guard_owned(Cons32DeviceStatus *status)
{
    uint32_t enabled = gfx_irq_save();

    *status = check_owner(false);
    return enabled;
}

void g2_guard_end(uint32_t enabled)
{
    gfx_irq_restore(enabled);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
