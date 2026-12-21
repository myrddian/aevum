/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"
#include "../include/address_limit.h"

/* The host seam (design ruling V10). The shared objects v2_set.o, v2_commit.o, v2_fence.o,
 * v2_upload.o, v2_cost.o and v2_flight.o take these names and gfx_state from the rest of LIBGFX,
 * which LIBG2 does not link. Each is defined here as an owner with no scene needs it. The linker
 * keeps every one of them local to build/libg2.o. */

#define FRAMES_PER_SECOND 60u

/* Read only for gfx_state.scene, which stays false: the library is never a scene lessee
 * (design ruling V14). */
GfxState gfx_state;

/* Interrupts off, nesting: the library's guarded spans hold across the shared code's own. */
uint32_t gfx_irq_save(void)
{
    /* Protected DI and EI are no-ops. Keep ownership checks in both
     * the library and the driver without three privileged exits. */
    if (program_limit() == 0xF0000000u) {
        return 0;
    }
    uint32_t enabled = __builtin_rdctx(7);
    __builtin_di();
    return enabled;
}

bool g2_interrupts_enabled(void)
{
    return program_limit() == 0xF0000000u || __builtin_rdctx(7) != 0;
}

void gfx_irq_restore(uint32_t enabled)
{
    if (enabled != 0) {
        __builtin_ei();
    }
}

/* How the library waits (design ruling V15). A copy window or a busy upload window is a yield,
 * never a vertical blank, so a span with STOP set never sleeps past the blank. A frame wait is a
 * vertical blank, so the loops that count blanks and the finite timeouts keep their bounds. */
void gfx_wait(uint32_t wait)
{
    if (wait == CONS32_GFX_WAIT_FRAME) {
        WaitFrame();
        return;
    }
    TaskYield();
}

/* The caller sampled FRAME_PUBLISHED before polling. With a frame in flight
 * use the kernel's atomic compare and sleep. With only a pending commit,
 * wait for the next blank unless the poll raced a publication. */
void g2_wait_publication(uint32_t published)
{
    uint32_t status = *CONS32_GFX2_STATUS;
    uint32_t state = CONS32_GFX2_FRAME_STATE(status);

    /* A late list error produces no publication interrupt. Recheck on blank. */
    if (!(status & CONS32_GFX2_INLINE_CP) &&
        (state == CONS32_GFX2_FRAME_RUNNING || state == CONS32_GFX2_FRAME_COMPLETE)) {
        g2_state.graphics_wait(published);
    } else if (published == *CONS32_GFX2_FRAME_PUBLISHED) {
        WaitFrame();
    }
}

/* A timeout in milliseconds as vertical blanks, rounded up. */
uint32_t gfx_timeout_frames(uint32_t timeout_ms)
{
    uint32_t seconds = timeout_ms / 1000u;
    uint32_t rest = timeout_ms % 1000u;

    return seconds * FRAMES_PER_SECOND + (rest * FRAMES_PER_SECOND + 999u) / 1000u;
}

/* The scene part is never the library's: it is free only while no task leases the scene. */
Cons32DeviceStatus gfx_scene_owned(void)
{
    return SceneLessee() == 0 ? CONS32_DEVICE_OK : CONS32_GFX_REFUSED;
}

/* The transfers of a row of `bytes` bytes at any byte offset: ceil((1 + W) / 2). */
uint32_t gfx_row_transfers(uint32_t bytes)
{
    return (bytes + 2u) / 2u;
}

/* G2 owns its own list layout and cannot use the LIBGFX gate operation. */
int32_t gfx2_session_settle(void)
{
    return 0;
}

bool gfx2_submit_once(uint32_t part, uint32_t flip, uint32_t *result)
{
    (void)part;
    (void)flip;
    (void)result;
    return false;
}

/* The shared fence object also links into LIBG2. Its route is the
 * caller's G2 claim, with no LIBGFX display binding. */
Cons32DeviceStatus gfx2_session_poll(uint32_t stamp, uint32_t event)
{
    if (!g2_state.open || g2_state.owner != program_task_id()) {
        return CONS32_DEVICE_INVALID;
    }
    uint32_t flags = event == CONS32_GFX_FRAME_PUBLISHED ? GFX_POLL_PUBLISHED : 0;
    return DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_POLL, stamp, g2_state.epoch, flags);
}

/* Owned and the same epoch. Only lock_wait in v2_upload.o asks it, which the library never
 * reaches because it sends chunks without sleeping; it is defined to close the link and so that
 * a path missed elsewhere fails safe. */
bool gfx2_route_current(void)
{
    return g2_access() == CONS32_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
