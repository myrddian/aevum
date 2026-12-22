/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"

#include <aevum_gfx2.h>

/* A scene session has private state and no raster. Neither opening nor closing it writes
 * a device word. A pending scene belongs to the lease until it returns. */
void gfx2_lease_open(void)
{
    uint32_t enabled = gfx_irq_save();

    gfx2_fences_init();
    gfx_irq_restore(enabled);
    gfx2_batch_reset();
    gfx2_queue_reset();
    gfx2_scene_reset();
    gfx2_state.programs_stale = true;
    gfx_state.detached = true;
}

void gfx2_lease_close(void)
{
    gfx2_scene_reset();
    gfx_state.detached = false;
}

/* GRAPHICS_RELEASE discarded the pending set, but the working scene part still belongs to
 * the lessee. Restore only the owner's gate, raster pair and flags. The next COMMIT carries
 * the lessee's armed part, including its stamp, scene size and flip. Interrupts are off. */
void gfx2_owner_reopen(void)
{
    volatile uint32_t *frame = AEVUM_GFX2_SLOT(GFX2_SLOT_FRAME);

    gfx2_gate_disarm(GFX2_PART_OWNER);
    AEVUM_GFX2_LIST[GFX2_OWNER_FIRST] = GFX2_JUMP(GFX2_SCENE_GATE);
    frame[0] = GFX2_RASTER_1024_0;
    frame[1] = GFX2_RASTER_1024_1;
    frame[GFX2_FRAME_FLAGS] |= GFX2_FRAME_RASTER_VALID;
    gfx2_fences_init();
    gfx2_state.programs_stale = true;
}

/* An owner batch recorded before the lease may already name slots 32 to 191. Once it
 * starts, the active copy has the descriptors and the lessee can take the working slots. */
bool gfx2_lease_busy(void)
{
    volatile uint32_t *record = AEVUM_GFX2_SLOT(GFX2_SLOT_GATES);
    uint32_t stamp;

    if (record[GFX2_OWNER_WIDE] != 0 &&
        (!gfx2_gate_armed(GFX2_PART_OWNER, &stamp) ||
         !GFX2_REACHED(*AEVUM_GFX2_FRAME_COMMIT, stamp))) {
        return true;
    }
    /* A scene submitted before the grant (or before a reopen) still needs its working
     * descriptors if the owner merges another commit before that scene starts. */
    return gfx2_gate_armed(GFX2_PART_SCENE, &stamp) &&
           !GFX2_REACHED(*AEVUM_GFX2_FRAME_COMMIT, stamp);
}

/* A queued scene freezes the whole producer slot. Stop dispatch before the
 * final check so a departed lessee's pending flip can be withdrawn safely.
 * GRAPHICS_RELEASE also clears the Display Copper selector and ONCE. */
static void discard_departed(void)
{
    uint32_t enabled = gfx_irq_save();
    uint32_t stamp;
    uint32_t author = AEVUM_GFX2_SLOT(GFX2_SLOT_GATES)[GFX2_SCENE_AUTHOR];

    if (author != 0 && author != (uint32_t)SceneLessee() && gfx2_route_current() &&
        gfx2_gate_armed(GFX2_PART_SCENE, &stamp) && stamp == *AEVUM_GFX2_COMMIT_SEQ &&
        AEVUM_GFX2_COMMIT_STATE(*AEVUM_GFX2_STATUS) == AEVUM_GFX2_COMMIT_PENDING) {
        *AEVUM_GFX2_CONTROL = AEVUM_GFX2_STOP | AEVUM_GFX2_ONCE;
        if (AEVUM_GFX2_COMMIT_STATE(*AEVUM_GFX2_STATUS) == AEVUM_GFX2_COMMIT_PENDING) {
            uint32_t copper = *AEVUM_DISPLAY_COPPER;
            *AEVUM_GRAPHICS_RELEASE = 1;
            *AEVUM_DISPLAY_COPPER = copper;
            *AEVUM_GFX2_CONTROL = AEVUM_GFX2_STOP | AEVUM_GFX2_ONCE;
            gfx2_gate_disarm(GFX2_PART_SCENE);
        }
    }
    gfx_irq_restore(enabled);
}

/* Even an open owner batch can find the slot frozen by a scene commit. */
AevumDeviceStatus gfx2_owner_slot(bool sleeps)
{
    while (gfx2_slot_busy()) {
        AevumDeviceStatus status = gfx2_commit_settle();
        if (status != AEVUM_DEVICE_OK && status != AEVUM_DEVICE_PENDING) {
            return status;
        }
        if (!gfx2_route_current()) {
            return AEVUM_DEVICE_CONFLICT;
        }
        discard_departed();
        if (!gfx2_slot_busy()) {
            break;
        }
        if (!sleeps) {
            return AEVUM_DEVICE_BUSY;
        }
        gfx_wait(AEVUM_GFX_WAIT_NONE);
    }
    return AEVUM_DEVICE_OK;
}

/* A lease can come and go without a single call by the owner. The scene writer in the gate
 * record lets the next owner call detect even that case. Do not discard the program's scene
 * record or its Copper moves when the banks and TRAM have changed hands. */
void gfx2_reclaim_scene(void)
{
    volatile uint32_t *record = AEVUM_GFX2_SLOT(GFX2_SLOT_GATES);

    if (gfx_state.scene) {
        record[GFX2_SCENE_WRITER] = gfx_state.owner;
    } else if (record[GFX2_SCENE_WRITER] != 0 && SceneLessee() == 0) {
        record[GFX2_SCENE_WRITER] = 0;
        gfx2_residency_reset();
        gfx2_scene_surfaces_reset();
        gfx2_rowtabs_forget();
        gfx2_stores_reset();
        gfx2_state.programs_stale = true;
        gfx2_state.sprites_stale = true;
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
