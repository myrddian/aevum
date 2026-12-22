/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"
#include "atlas.h"

#include <string.h>

/* g2_submit (spec/abi/libg2-v1.md#frames-fences-and-waits): the epoch test, the list walked once
 * and checked with its first pass built in RAM, then for each pass the slot, the owner part
 * written through the shadow and the commit span; only the last pass flips. Nothing is
 * committed unless every command is valid and the list fits G2_PASS_LIMIT passes. */

#define FLAGS (AEVUM_G2_FLIP | AEVUM_G2_WAIT | AEVUM_G2_NOWAIT | AEVUM_G2_REBUILD)

/* What the call may not do before it waits: a bad argument is INVALID, raw mode and a scene
 * lease are BUSY (design ruling V14; the raw gate is tested before the slot wait), and so is a
 * AEVUM_G2_WAIT that cannot sleep: the call would have to wait for the publication. */
static AevumDeviceStatus admitted(uint32_t flags, uint32_t *fence, bool sleeps)
{
    AevumDeviceStatus status = g2_access();

    if (status == AEVUM_DEVICE_OK && ((flags & ~FLAGS) != 0 || !g2_word_buffer(fence, 4u))) {
        status = AEVUM_DEVICE_INVALID;
    }
    if (status == AEVUM_DEVICE_OK && SceneLessee() != 0) {
        g2_shadow_invalidate(); /* a lessee owns slots 32 to 191 */
        status = AEVUM_DEVICE_BUSY;
    }
    if (status == AEVUM_DEVICE_OK && g2_state.raw) {
        status = AEVUM_DEVICE_BUSY;
    }
    if (status == AEVUM_DEVICE_OK && (flags & AEVUM_G2_WAIT) != 0 && !sleeps) {
        status = AEVUM_DEVICE_BUSY;
    }
    return status;
}

/* Each pass starts before the next is written: the slot wait between them. A pass after the
 * first is emitted again from its mark. A list of more than one pass leaves the shadow invalid,
 * whatever happened, once a pass has been written. */
static AevumDeviceStatus passes(const G2Plan *plan, uint32_t flags, bool sleeps, uint32_t *stamp)
{
    AevumDeviceStatus status = AEVUM_DEVICE_OK;
    bool written = false;

    for (uint32_t p = 0; p < plan->passes && status == AEVUM_DEVICE_OK; p++) {
        bool last = p + 1u == plan->passes;
        if (p != 0) {
            status = g2_list_pass(plan, p);
        }
        if (status == AEVUM_DEVICE_OK) {
            status = g2_slot_wait(sleeps);
        }
        if (status == AEVUM_DEVICE_OK && p == 0) {
            status = g2_atlas_upload(&g2_state.submit.text_bytes); /* step 3, text */
        }
        if (status == AEVUM_DEVICE_OK) {
            written = true;
            uint32_t flip = last && (flags & AEVUM_G2_FLIP) != 0 ? 1u : 0u;
            status = g2_part_commit(flip, stamp);
        }
        if (status == AEVUM_DEVICE_OK) {
            g2_atlas_committed();
        }
    }
    if (written && plan->passes > 1u) {
        g2_shadow_invalidate();
    }
    return status;
}

static AevumDeviceStatus submit(const AevumG2List *list, uint32_t flags, uint32_t *fence)
{
    bool sleeps = (flags & AEVUM_G2_NOWAIT) == 0 && g2_interrupts_enabled();
    AevumDeviceStatus status = admitted(flags, fence, sleeps);
    uint32_t stamp = 0;
    G2Plan plan;

    if (status == AEVUM_DEVICE_OK && g2_state.truecolour) {
        status = AEVUM_DEVICE_FAULT_UNAVAILABLE; /* draw lists are indexed; see g2_tc_fill */
    }
    g2_state.task_known = status == AEVUM_DEVICE_OK;
    if (status == AEVUM_DEVICE_OK && (flags & AEVUM_G2_REBUILD) != 0) {
        g2_shadow_invalidate(); /* before the part is built against the shadow */
    }
    if (status == AEVUM_DEVICE_OK) {
        g2_atlas_begin();
        g2_part_open();
        status = g2_list_plan(list, &g2_part, &plan);
    }
    if (status == AEVUM_DEVICE_OK && plan.passes > 1u && !sleeps) {
        status = AEVUM_DEVICE_BUSY;
    }
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    status = passes(&plan, flags, sleeps, &stamp);
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    g2_state.submit.commands = plan.commands;
    *fence = stamp;
    return (flags & AEVUM_G2_WAIT) != 0 ? g2_wait_published(stamp) : AEVUM_DEVICE_OK;
}

AevumDeviceStatus g2_submit(AevumG2List *list, uint32_t flags, uint32_t *fence)
{
    memset(&g2_state.submit, 0, sizeof(g2_state.submit));
    g2_state.submitting = true;
    AevumDeviceStatus status = submit(list, flags, fence);
    g2_state.submitting = false;
    g2_state.task_known = false;
    return status;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
