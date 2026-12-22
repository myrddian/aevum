/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "internal.h"
#include "../include/address_limit.h"
#include <aevum_g2_driver.h>

/* These entry points accept resolved arguments. Protect each device write against
 * lending or an epoch change, even when the session was checked at frame begin. */
#define RUN_WORDS 16u
#define G2_ALARM_IRQ (1u << 1) /* SleepEdges uses timer 1. */
#define G2_RECHECK_EDGES 16384u /* 512 microseconds at 32 MHz. */

/* Only this raw session can submit. A free slot stays writable until its
 * next commit or a handoff. The guard on each span checks ownership and
 * epoch after this observation. A discarded stamp still needs the full poll. */
static AevumDeviceStatus writable(void)
{
    AevumDeviceStatus status = AEVUM_DEVICE_OK;

    if (g2_state.probe_wait || (!g2_state.writable &&
        (gfx2_slot_busy() || !gfx2_started(gfx2_state.issued)))) {
        status = g2_slot_wait(true);
    }
    /* Protected callers cannot ring COMMIT behind the VxD. Recheck
     * ownership and epoch at every span, even on this path. */
    g2_state.writable = !status && g2_state.raw && program_limit() == 0xF0000000u;
    return status;
}

AevumDeviceStatus g2_driver_words(uint32_t first, const uint32_t *words, uint32_t count)
{
    if (count == 0) {
        return AEVUM_DEVICE_OK;
    }
    AevumDeviceStatus status = writable();
    return status == AEVUM_DEVICE_OK ? g2_copy_words(AEVUM_GFX2_LIST + first, words, count)
                                      : status;
}

AevumDeviceStatus g2_driver_slot(uint32_t slot, const uint32_t *words)
{
    AevumDeviceStatus status = writable();
    if (status == AEVUM_DEVICE_OK) {
        status = g2_copy_words(AEVUM_GFX2_SLOT(slot), words, AEVUM_GFX2_SLOT_WORDS);
    }
    if (status == AEVUM_DEVICE_OK) {
        g2_raw_named_write(slot, words);
    }
    return status;
}

/* The protected driver accepts the same transfer slots in checked groups.
 * A short tail still fits directly in the commit guard. */
static AevumDeviceStatus patch_group(const AevumG2Patch *patches, uint32_t n)
{
    uint32_t pairs[2 * GFX_PATCH_MAX];

    for (uint32_t i = 0; i < n; i++) {
        pairs[2 * i] = patches[i].slot * AEVUM_GFX2_SLOT_WORDS + patches[i].word;
        pairs[2 * i + 1] = patches[i].value;
    }
    return DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PATCH, (uint32_t)pairs, n, g2_state.epoch);
}

static AevumDeviceStatus patch_runs(const AevumG2Patch *patches, uint32_t count,
                                     uint32_t *written)
{
    AevumDeviceStatus status = writable();
    uint32_t left = count;
    while (left && status == AEVUM_DEVICE_OK) {
        uint32_t run = left < RUN_WORDS ? left : RUN_WORDS;
        /* PATCH checks this task's claim and epoch in the same masked
         * call as the write. Keep the explicit guards for probe hooks. */
        if (g2_state.single_raster && g2_state.open && program_limit() == 0xF0000000u &&
            g2_state.owner == program_task_id() && !g2_state.probe_before && !g2_state.probe) {
            status = patch_group(patches, run);
            if (!status) {
                left -= run;
                patches += run;
            }
            continue;
        }
        uint32_t enabled = g2_guard_begin(&status);
        if (status == AEVUM_DEVICE_OK) {
            if (program_limit() == 0xF0000000u) {
                status = patch_group(patches, run);
                if (!status) {
                    left -= run;
                    patches += run;
                }
            } else {
                left -= run;
                do {
                    AEVUM_GFX2_SLOT(patches->slot)[patches->word] = patches->value;
                    patches++;
                } while (--run);
            }
        }
        g2_guard_end(enabled);
    }
    *written = count - left;
    return status;
}

AevumDeviceStatus g2_driver_patch(const AevumG2Patch *patches, uint32_t count)
{
    uint32_t written;
    return count ? patch_runs(patches, count, &written) : AEVUM_DEVICE_OK;
}

/* The commit's first span: the flip bits of the frame descriptor, STOP and ONCE, COMMIT. Another
 * commit's open copy window is BUSY. `*was_free` is whether a free-running list was in force. */
static AevumDeviceStatus commit_start(uint32_t flags, bool *was_free, const AevumG2Patch *tail,
                                       uint32_t count)
{
    AevumDeviceStatus status;
    uint32_t enabled = g2_guard_begin(&status);

    if (status == AEVUM_DEVICE_OK && gfx2_slot_busy()) {
        status = AEVUM_DEVICE_BUSY;
    }
    if (status == AEVUM_DEVICE_OK) {
        status = gfx2_uploads_drained();
    }
    if (status == AEVUM_DEVICE_OK) {
        while (count) {
            AEVUM_GFX2_SLOT(tail->slot)[tail->word] = tail->value;
            tail++;
            count--;
        }
        volatile uint32_t *frame = AEVUM_GFX2_SLOT(GFX2_SLOT_FRAME);
        uint32_t word = GFX2_FRAME_RASTER_VALID;
        if (flags & AEVUM_G2_RAW_FLIP_RASTER) {
            word |= GFX2_FRAME_FLIP_RASTER;
        }
        /* A scene surface can be read or written without flipping its pair. */
        if (g2_raw_has_scene() || (flags & AEVUM_G2_RAW_FLIP_SCENE)) {
            word |= GFX2_FRAME_SCENE_VALID;
        }
        if (flags & AEVUM_G2_RAW_FLIP_SCENE) {
            word |= GFX2_FRAME_FLIP_SCENE;
        }
        frame[GFX2_FRAME_FLAGS] = word;
        *was_free = g2_state.free_running;
        *AEVUM_GFX2_CONTROL = AEVUM_GFX2_STOP | AEVUM_GFX2_ONCE;
        gfx2_state.commit_seq = gfx2_commit_write();
        g2_state.free_running = false;
    }
    g2_guard_end(enabled);
    return status;
}

/* One look at the copy window's end, in a guarded span: PENDING clears STOP, with ONCE unless the
 * list is to run freely; a refusal of this commit puts back the control of the list in force.
 * A failed guard writes nothing: the kernel's release at the handover discarded the commit. */
static AevumDeviceStatus commit_look(uint32_t flags, bool was_free)
{
    AevumDeviceStatus status;
    uint32_t enabled = g2_guard_begin(&status);

    if (status == AEVUM_DEVICE_OK) {
        uint32_t state = AEVUM_GFX2_COMMIT_STATE(*AEVUM_GFX2_STATUS);
        bool repeat = (flags & AEVUM_G2_RAW_REPEAT) != 0;
        if (state == AEVUM_GFX2_COMMIT_VALIDATING) {
            status = AEVUM_DEVICE_PENDING;
        } else if (state == AEVUM_GFX2_COMMIT_PENDING) {
            *AEVUM_GFX2_CONTROL = repeat ? 0u : AEVUM_GFX2_ONCE;
            g2_state.free_running = repeat;
        } else if (state == AEVUM_GFX2_COMMIT_REFUSED &&
                   *AEVUM_GFX2_COMMIT_SEQ == gfx2_state.commit_seq) {
            if (was_free) {
                *AEVUM_GFX2_CONTROL = 0;
                g2_state.free_running = true;
            }
            status = AEVUM_DEVICE_INVALID;
        } else {
            status = AEVUM_DEVICE_CONFLICT;
        }
    }
    g2_guard_end(enabled);
    return status;
}

/* With the inline CP the previous list may still own the walker after
 * the copy ends. A full pair has to reach blank before it can advance.
 * Validation itself has no completion IRQ, and a refusal will never
 * publish. Use a timer alarm in that case and recheck under the guard.
 * Allow short copies to complete without scheduling a context switch. */
static AevumDeviceStatus commit_settle(uint32_t flags, bool was_free, bool sleeps)
{
    uint32_t first = *AEVUM_VIDEO_FRAME;
    for (uint32_t checks = 0;; checks++) {
        AevumDeviceStatus status = commit_look(flags, was_free);
        if (status != AEVUM_DEVICE_PENDING) {
            return status;
        }
        if (*AEVUM_VIDEO_FRAME - first >= G2_SETTLE_FRAMES) {
            return AEVUM_DEVICE_CONFLICT;
        }
        if (!sleeps || checks < 2) {
            continue;
        }
        uint32_t irq = *AEVUM_IRQ_ENABLE;
        uint32_t published = *AEVUM_GFX2_FRAME_PUBLISHED;
        uint32_t started = *AEVUM_GFX2_FRAME_STARTED;
        uint32_t control = *AEVUM_GFX2_STATUS;
        if (AEVUM_GFX2_COMMIT_STATE(control) != AEVUM_GFX2_COMMIT_VALIDATING) {
            continue;
        }
        if ((control & AEVUM_GFX2_INLINE_CP) && started - published == 2u &&
            (irq & AEVUM_IRQ_VBLANK) && *AEVUM_GFX2_FRAME_PUBLISHED == published) {
            WaitFrame();
        } else if ((control & AEVUM_GFX2_INLINE_CP) && g2_state.sleep_edges != NULL &&
                   (irq & G2_ALARM_IRQ) && g2_state.sleep_edges(G2_RECHECK_EDGES) == 0) {
            continue;
        } else {
            gfx_wait(AEVUM_GFX_WAIT_NONE);
        }
    }
}

/* An accepted commit is the session's newest fence, and its surfaces the newest named set. */
static void committed(uint32_t stamp, uint32_t flags)
{
    gfx2_state.oldest = gfx2_state.prior;
    gfx2_state.prior = gfx2_state.issued;
    gfx2_state.issued = stamp;
    g2_raw_named_commit(stamp, (flags & AEVUM_G2_RAW_REPEAT) != 0);
}

/* The session's last commit must have started first, as for a part, so no list is replaced
 * before it ran. A refused commit is not a fence: *fence is left as it was. */
AevumDeviceStatus g2_driver_patch_commit(const AevumG2Patch *patches, uint32_t count,
                                          uint32_t flags, uint32_t *fence, uint32_t *written)
{
    bool sleeps = g2_interrupts_enabled();
    bool was_free = false;
    if (g2_state.single_raster && (g2_raw_has_scene() || (flags & AEVUM_G2_RAW_FLIP_SCENE))) {
        *written = 0;
        return AEVUM_DEVICE_FAULT_UNAVAILABLE;
    }
    /* Keep at most thirteen trailing patches in the guard that writes
     * the frame flags, CONTROL and COMMIT. A BUSY retry writes no tail. */
    uint32_t tail = count % RUN_WORDS;
    if (tail > RUN_WORDS - 3u || (tail && program_limit() == 0xF0000000u)) {
        tail = 0;
    }
    AevumDeviceStatus status;
    if (count > tail) {
        status = patch_runs(patches, count - tail, written);
        patches += count - tail;
    } else {
        *written = 0;
        status = writable();
    }
    uint32_t result[3];
    int32_t sent = 0;
    if (status == AEVUM_DEVICE_OK && g2_state.single_raster && g2_state.raw &&
        !(flags & AEVUM_G2_RAW_REPEAT) && program_limit() == 0xF0000000u &&
        !g2_state.probe_before && !g2_state.probe && g2_state.owner == program_task_id()) {
        sent = DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_RAW, (flags & AEVUM_G2_RAW_FLIP_RASTER) != 0,
                             g2_state.epoch, (uint32_t)result);
        if (sent > 0) {
            gfx2_state.commit_seq = result[0];
            was_free = g2_state.free_running;
            g2_state.free_running = false;
            g2_state.writable = false;
        }
    }
    while (sent <= 0 && status == AEVUM_DEVICE_OK) {
        g2_state.writable = false;
        status = commit_start(flags, &was_free, patches, tail);
        if (status != AEVUM_DEVICE_BUSY || !sleeps) {
            break;
        }
        gfx_wait(AEVUM_GFX_WAIT_NONE);
        status = AEVUM_DEVICE_OK;
    }
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    *written = count;
    uint32_t stamp = gfx2_state.commit_seq;
    if (sent == 2) {
        gfx2_fences_observe(result[1], result[2]);
    } else {
        status = commit_settle(flags, was_free, sleeps);
        if (status == AEVUM_DEVICE_OK) {
            gfx2_fences_note();
        }
    }
    if (status == AEVUM_DEVICE_OK) {
        committed(stamp, flags);
        *fence = stamp;
    }
    return status;
}

AevumDeviceStatus g2_driver_commit(uint32_t flags, uint32_t *fence)
{
    uint32_t written;
    return g2_driver_patch_commit(NULL, 0, flags, fence, &written);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
