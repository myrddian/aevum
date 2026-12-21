/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"
#include "v2_hold.h"
#include "../include/address_limit.h"

#include <cons32_gfx2.h>

/* Committing a frame (spec/abi/libgfx-v3-frames.md#committing-a-frame). Every commit sets STOP
 * before COMMIT and only an observed PENDING clears it, so with ONCE no list runs twice. */

/* Whose a part is: the scene part is the scene holder's, and the owner part never a lessee's. */
static Cons32DeviceStatus part_owned(uint32_t part)
{
    if (part == GFX2_PART_SCENE || (part == GFX2_PART_BOTH && !gfx_state.scene)) {
        return gfx_scene_owned();
    }
    return gfx_state.scene ? CONS32_GFX_REFUSED : CONS32_DEVICE_OK;
}

/* Step 2: a part whose frame has started is disarmed, the other session's as well as the
 * caller's, before a commit could carry it a second time. */
static void disarm_started(void)
{
    uint32_t latched = *CONS32_GFX2_FRAME_COMMIT;

    for (uint32_t part = GFX2_PART_OWNER; part <= GFX2_PART_SCENE; part++) {
        uint32_t stamp;
        if (gfx2_gate_armed(part, &stamp) && GFX2_REACHED(latched, stamp)) {
            gfx2_gate_disarm(part);
        }
    }
}

/* Step 3. A part still armed by a commit that has not started keeps its stamp, and its flip. */
static uint32_t arm(uint32_t part, uint32_t flip)
{
    uint32_t stamp;

    if (!gfx2_gate_armed(part, &stamp)) {
        stamp = *CONS32_GFX2_COMMIT_SEQ + 1u;
        gfx2_gate_arm(part, stamp);
    }
    if (flip) {
        gfx2_gate_flip(part);
    }
    return stamp;
}

static void submitted(uint32_t part, uint32_t stamp, const uint32_t *result)
{
    gfx2_state.part = part;
    gfx2_state.settling = true;
    if (stamp != gfx2_state.issued && GFX2_REACHED(stamp, gfx2_state.issued)) {
        if (result) {
            gfx2_fences_observe(result[1], result[2]);
        } else {
            gfx2_fences_note();
        }
        gfx2_state.oldest = gfx2_state.prior;
        gfx2_state.prior = gfx2_state.issued;
        gfx2_state.issued = stamp;
    }
}

Cons32DeviceStatus gfx2_commit_start(uint32_t part, uint32_t flip, uint32_t *stamp)
{
    uint32_t enabled = gfx_irq_save();
    uint32_t result[3];
    if (gfx2_submit_once(part, flip, result)) {
        *stamp = result[0];
        gfx2_state.commit_seq = result[0];
        submitted(part, *stamp, result);
        gfx_irq_restore(enabled);
        return CONS32_DEVICE_OK;
    }
    Cons32DeviceStatus status = part_owned(part);

    /* The first commit sets ONCE. Even before that, ownership and epoch must agree. */
    if ((gfx_state.epoch_current && !gfx_state.epoch_current()) ||
        (gfx_state.scene && (*CONS32_GFX2_CONTROL & CONS32_GFX2_ONCE) == 0)) {
        status = CONS32_DEVICE_CONFLICT;
    }
    if (status == CONS32_DEVICE_OK && gfx2_slot_busy()) {
        status = CONS32_DEVICE_BUSY;
    }
    /* The driver's uploads have drained, so the device never defers one of its frames. */
    if (status == CONS32_DEVICE_OK) {
        status = gfx2_uploads_drained();
    }
    if (status == CONS32_DEVICE_OK) {
        /* The driver can replace both gates in one protected exit only
         * when neither part needs to carry a pending stamp forward. */
        bool batch = program_limit() == 0xF0000000u && !gfx_state.scene &&
                     DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_GATES, part, flip, gfx2_state.scene_size) == 1;
        if (!batch) {
            /* Stop before sampling FRAME_COMMIT. An intervening blank must not start a part
             * between our check and the replacement commit and make it run twice. */
            *CONS32_GFX2_CONTROL = CONS32_GFX2_STOP | CONS32_GFX2_ONCE;
            disarm_started();
            if (part == GFX2_PART_OWNER && GFX_V2()) {
                uint32_t author = CONS32_GFX2_SLOT(GFX2_SLOT_GATES)[GFX2_SCENE_AUTHOR];
                if (author != 0 && author != (uint32_t)SceneLessee()) {
                    gfx2_gate_disarm(GFX2_PART_SCENE);
                }
            }
            if (part == GFX2_PART_BOTH) {
                (void)arm(GFX2_PART_OWNER, flip & 1u);
                *stamp = arm(GFX2_PART_SCENE, flip >> 1);
            } else {
                *stamp = arm(part, flip);
            }
        }
        gfx2_state.commit_seq = gfx2_commit_write();
        if (batch) {
            *stamp = gfx2_state.commit_seq;
        }
        submitted(part, *stamp, NULL);
    }
    gfx_irq_restore(enabled);
    return status;
}

/* The second span. A refusal is the caller's only while COMMIT_SEQ is still its own commit's: a
 * later commit by the other session carried this part too, and its result is that session's. */
Cons32DeviceStatus gfx2_commit_settle(void)
{
    Cons32DeviceStatus status = CONS32_DEVICE_OK;

    if (!gfx2_state.settling) {
        return status;
    }
    uint32_t enabled = gfx_irq_save();
    int32_t done = gfx2_session_settle();
    if (done == 1 || done == 2) {
        gfx2_state.settling = done == 2;
        gfx_irq_restore(enabled);
        return done == 2 ? CONS32_DEVICE_PENDING : CONS32_DEVICE_OK;
    }
    if (GFX_V2() && gfx_state.opened && !gfx2_route_current()) {
        gfx2_state.settling = false;
        gfx_irq_restore(enabled);
        return CONS32_DEVICE_CONFLICT;
    }
    uint32_t state = CONS32_GFX2_COMMIT_STATE(*CONS32_GFX2_STATUS);
    if (state == CONS32_GFX2_COMMIT_VALIDATING) {
        status = CONS32_DEVICE_PENDING;
    } else {
        if (state == CONS32_GFX2_COMMIT_PENDING) {
            *CONS32_GFX2_CONTROL = CONS32_GFX2_ONCE;
        } else if (state == CONS32_GFX2_COMMIT_REFUSED &&
                   *CONS32_GFX2_COMMIT_SEQ == gfx2_state.commit_seq) {
            if (gfx2_state.part != GFX2_PART_SCENE) {
                gfx2_gate_disarm(GFX2_PART_OWNER);
            }
            if (gfx2_state.part != GFX2_PART_OWNER) {
                gfx2_gate_disarm(GFX2_PART_SCENE);
            }
            status = CONS32_DEVICE_IO;
        }
        gfx2_state.settling = false;
    }
    gfx_irq_restore(enabled);
    return status;
}

/* With interrupts off the caller cannot sleep: an open window is BUSY before the commit, and
 * after it the window, 5,120 edges, is polled to its end. */
Cons32DeviceStatus gfx2_commit(uint32_t part, uint32_t flip, uint32_t *stamp)
{
    bool sleeps = GFX_CAN_SLEEP();
    Cons32DeviceStatus status = gfx2_commit_start(part, flip, stamp);

    while (status == CONS32_DEVICE_BUSY && sleeps) {
        gfx_wait(CONS32_GFX_WAIT_NONE);
        status = gfx2_commit_start(part, flip, stamp);
    }
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    status = gfx2_commit_settle();
    while (status == CONS32_DEVICE_PENDING) {
        if (sleeps) {
            gfx_wait(CONS32_GFX_WAIT_NONE);
        }
        status = gfx2_commit_settle();
    }
    return status;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
