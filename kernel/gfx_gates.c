/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "driver_request.h"
#include "gfx_device.h"
#include "seq_internal.h"

#include <cons32_gfx2.h>
#include <gfx_working_set.h>

/* Retire the parts which have started, then arm the requested part(s)
 * for the next COMMIT. This is LIBGFX's single-owner working set only. */
static void replace_gates(uint32_t part, uint32_t flip, uint32_t size)
{
    volatile uint32_t *record = CONS32_GFX2_SLOT(GFX2_SLOT_GATES);
    volatile uint32_t *frame = CONS32_GFX2_SLOT(GFX2_SLOT_FRAME);
    uint32_t stamp = *CONS32_GFX2_COMMIT_SEQ + 1u;
    uint32_t flags = frame[GFX2_FRAME_FLAGS];

    for (uint32_t i = GFX2_PART_OWNER; i <= GFX2_PART_SCENE; i++) {
        bool scene = i == GFX2_PART_SCENE;
        uint32_t mask = scene ? GFX2_FRAME_FLIP_SCENE : GFX2_FRAME_FLIP_RASTER;
        uint32_t gate = scene ? GFX2_SCENE_GATE : GFX2_OWNER_GATE;

        if (record[2u * i]) {
            CONS32_GFX2_LIST[gate] = GFX2_JUMP(scene ? GFX2_LIST_END : GFX2_SCENE_GATE);
            flags &= ~mask;
            record[2u * i] = 0;
            record[scene ? GFX2_SCENE_AUTHOR : GFX2_OWNER_WIDE] = 0;
        }
        if (part != i && part != GFX2_PART_BOTH) {
            continue;
        }
        record[2u * i + 1u] = stamp;
        record[2u * i] = 1;
        CONS32_GFX2_LIST[gate] = GFX2_FENCE;
        if (part == GFX2_PART_BOTH ? flip & (1u << i) : flip) {
            if (scene) {
                if (!(flags & mask)) {
                    record[GFX2_PREVIOUS_SIZE] = frame[GFX2_FRAME_SCENE_SIZE];
                }
                frame[GFX2_FRAME_SCENE_SIZE] = size;
                flags |= GFX2_FRAME_SCENE_VALID;
            }
            flags |= mask;
        }
    }
    frame[GFX2_FRAME_FLAGS] = flags;
}

/* The caller already drained uploads and checked the commit slot.
 * Decline without any write if an old stamp must survive. A blank can
 * advance FRAME_COMMIT during the check, never unstart a started part.
 * With interrupts masked only our caller can arm a new part. */
int32_t gfx_prepare_gates(uint32_t part, uint32_t flip, uint32_t size)
{
    const volatile uint32_t *record = CONS32_GFX2_SLOT(GFX2_SLOT_GATES);
    uint32_t enabled = __builtin_rdctx(7);
    int32_t changed = 0;

    __builtin_di();
    if (part <= GFX2_PART_BOTH && flip <= (part == GFX2_PART_BOTH ? 3u : 1u) &&
        gfx_device_v2 && graphics_owned(sched_current()) && !SceneLessee() && !record[GFX2_SCENE_AUTHOR]) {
        uint32_t started = *CONS32_GFX2_FRAME_COMMIT;
        if ((!record[0] || GFX2_REACHED(started, record[1])) &&
            (!record[2] || GFX2_REACHED(started, record[3]))) {
            *CONS32_GFX2_CONTROL = CONS32_GFX2_STOP | CONS32_GFX2_ONCE;
            replace_gates(part, flip, size);
            changed = 1;
        }
    }
    if (enabled) {
        __builtin_ei();
    }
    return changed;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
