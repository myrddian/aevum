/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "internal.h"
#include "../include/address_limit.h"
#include <cons32_g2_driver.h>

/* These entry points accept resolved arguments. Protect each device write against
 * lending or an epoch change, even when the session was checked at frame begin. */
#define RUN_WORDS 16u
#define G2_ALARM_IRQ (1u << 1) /* SleepEdges uses timer 1. */
#define G2_RECHECK_EDGES 16384u /* 512 microseconds at 32 MHz. */

/* Only this raw session can submit. A free slot stays writable until its
 * next commit or a handoff. The guard on each span checks ownership and
 * epoch after this observation. A discarded stamp still needs the full poll. */
static Cons32DeviceStatus writable(void)
{
    Cons32DeviceStatus status = CONS32_DEVICE_OK;

    if (g2_state.probe_wait || (!g2_state.writable &&
        (gfx2_slot_busy() || !gfx2_started(gfx2_state.issued)))) {
        status = g2_slot_wait(true);
    }
    /* Protected callers cannot ring COMMIT behind the VxD. Recheck
     * ownership and epoch at every span, even on this path. */
    g2_state.writable = !status && g2_state.raw && program_limit() == 0xF0000000u;
    return status;
}

Cons32DeviceStatus g2_driver_words(uint32_t first, const uint32_t *words, uint32_t count)
{
    if (count == 0) {
        return CONS32_DEVICE_OK;
    }
    Cons32DeviceStatus status = writable();
    return status == CONS32_DEVICE_OK ? g2_copy_words(CONS32_GFX2_LIST + first, words, count)
                                      : status;
}

Cons32DeviceStatus g2_driver_slot(uint32_t slot, const uint32_t *words)
{
    Cons32DeviceStatus status = writable();
    if (status == CONS32_DEVICE_OK) {
        status = g2_copy_words(CONS32_GFX2_SLOT(slot), words, CONS32_GFX2_SLOT_WORDS);
    }
    if (status == CONS32_DEVICE_OK) {
        g2_raw_named_write(slot, words);
    }
    return status;
}

/* The protected driver accepts the same transfer slots in checked groups.
 * A short tail still fits directly in the commit guard. */
static Cons32DeviceStatus patch_group(const Cons32G2Patch *patches, uint32_t n)
{
    uint32_t pairs[2 * GFX_PATCH_MAX];

    for (uint32_t i = 0; i < n; i++) {
        pairs[2 * i] = patches[i].slot * CONS32_GFX2_SLOT_WORDS + patches[i].word;
        pairs[2 * i + 1] = patches[i].value;
    }
    return DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PATCH, (uint32_t)pairs, n, g2_state.epoch);
}

static Cons32DeviceStatus patch_runs(const Cons32G2Patch *patches, uint32_t count,
                                     uint32_t *written)
{
    Cons32DeviceStatus status = writable();
    uint32_t left = count;
    while (left && status == CONS32_DEVICE_OK) {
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
        if (status == CONS32_DEVICE_OK) {
            if (program_limit() == 0xF0000000u) {
                status = patch_group(patches, run);
                if (!status) {
                    left -= run;
                    patches += run;
                }
            } else {
                left -= run;
                do {
                    CONS32_GFX2_SLOT(patches->slot)[patches->word] = patches->value;
                    patches++;
                } while (--run);
            }
        }
        g2_guard_end(enabled);
    }
    *written = count - left;
    return status;
}

Cons32DeviceStatus g2_driver_patch(const Cons32G2Patch *patches, uint32_t count)
{
    uint32_t written;
    return count ? patch_runs(patches, count, &written) : CONS32_DEVICE_OK;
}

/* The commit's first span: the flip bits of the frame descriptor, STOP and ONCE, COMMIT. Another
 * commit's open copy window is BUSY. `*was_free` is whether a free-running list was in force. */
static Cons32DeviceStatus commit_start(uint32_t flags, bool *was_free, const Cons32G2Patch *tail,
                                       uint32_t count)
{
    Cons32DeviceStatus status;
    uint32_t enabled = g2_guard_begin(&status);

    if (status == CONS32_DEVICE_OK && gfx2_slot_busy()) {
        status = CONS32_DEVICE_BUSY;
    }
    if (status == CONS32_DEVICE_OK) {
        status = gfx2_uploads_drained();
    }
    if (status == CONS32_DEVICE_OK) {
        while (count) {
            CONS32_GFX2_SLOT(tail->slot)[tail->word] = tail->value;
            tail++;
            count--;
        }
        volatile uint32_t *frame = CONS32_GFX2_SLOT(GFX2_SLOT_FRAME);
        uint32_t word = GFX2_FRAME_RASTER_VALID;
        if (flags & CONS32_G2_RAW_FLIP_RASTER) {
            word |= GFX2_FRAME_FLIP_RASTER;
        }
        /* A scene surface can be read or written without flipping its pair. */
        if (g2_raw_has_scene() || (flags & CONS32_G2_RAW_FLIP_SCENE)) {
            word |= GFX2_FRAME_SCENE_VALID;
        }
        if (flags & CONS32_G2_RAW_FLIP_SCENE) {
            word |= GFX2_FRAME_FLIP_SCENE;
        }
        frame[GFX2_FRAME_FLAGS] = word;
        *was_free = g2_state.free_running;
        *CONS32_GFX2_CONTROL = CONS32_GFX2_STOP | CONS32_GFX2_ONCE;
        gfx2_state.commit_seq = gfx2_commit_write();
        g2_state.free_running = false;
    }
    g2_guard_end(enabled);
    return status;
}

/* One look at the copy window's end, in a guarded span: PENDING clears STOP, with ONCE unless the
 * list is to run freely; a refusal of this commit puts back the control of the list in force.
 * A failed guard writes nothing: the kernel's release at the handover discarded the commit. */
static Cons32DeviceStatus commit_look(uint32_t flags, bool was_free)
{
    Cons32DeviceStatus status;
    uint32_t enabled = g2_guard_begin(&status);

    if (status == CONS32_DEVICE_OK) {
        uint32_t state = CONS32_GFX2_COMMIT_STATE(*CONS32_GFX2_STATUS);
        bool repeat = (flags & CONS32_G2_RAW_REPEAT) != 0;
        if (state == CONS32_GFX2_COMMIT_VALIDATING) {
            status = CONS32_DEVICE_PENDING;
        } else if (state == CONS32_GFX2_COMMIT_PENDING) {
            *CONS32_GFX2_CONTROL = repeat ? 0u : CONS32_GFX2_ONCE;
            g2_state.free_running = repeat;
        } else if (state == CONS32_GFX2_COMMIT_REFUSED &&
                   *CONS32_GFX2_COMMIT_SEQ == gfx2_state.commit_seq) {
            if (was_free) {
                *CONS32_GFX2_CONTROL = 0;
                g2_state.free_running = true;
            }
            status = CONS32_DEVICE_INVALID;
        } else {
            status = CONS32_DEVICE_CONFLICT;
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
static Cons32DeviceStatus commit_settle(uint32_t flags, bool was_free, bool sleeps)
{
    uint32_t first = *CONS32_VIDEO_FRAME;
    for (uint32_t checks = 0;; checks++) {
        Cons32DeviceStatus status = commit_look(flags, was_free);
        if (status != CONS32_DEVICE_PENDING) {
            return status;
        }
        if (*CONS32_VIDEO_FRAME - first >= G2_SETTLE_FRAMES) {
            return CONS32_DEVICE_CONFLICT;
        }
        if (!sleeps || checks < 2) {
            continue;
        }
        uint32_t irq = *CONS32_IRQ_ENABLE;
        uint32_t published = *CONS32_GFX2_FRAME_PUBLISHED;
        uint32_t started = *CONS32_GFX2_FRAME_STARTED;
        uint32_t control = *CONS32_GFX2_STATUS;
        if (CONS32_GFX2_COMMIT_STATE(control) != CONS32_GFX2_COMMIT_VALIDATING) {
            continue;
        }
        if ((control & CONS32_GFX2_INLINE_CP) && started - published == 2u &&
            (irq & CONS32_IRQ_VBLANK) && *CONS32_GFX2_FRAME_PUBLISHED == published) {
            WaitFrame();
        } else if ((control & CONS32_GFX2_INLINE_CP) && g2_state.sleep_edges != NULL &&
                   (irq & G2_ALARM_IRQ) && g2_state.sleep_edges(G2_RECHECK_EDGES) == 0) {
            continue;
        } else {
            gfx_wait(CONS32_GFX_WAIT_NONE);
        }
    }
}

/* An accepted commit is the session's newest fence, and its surfaces the newest named set. */
static void committed(uint32_t stamp, uint32_t flags)
{
    gfx2_state.oldest = gfx2_state.prior;
    gfx2_state.prior = gfx2_state.issued;
    gfx2_state.issued = stamp;
    g2_raw_named_commit(stamp, (flags & CONS32_G2_RAW_REPEAT) != 0);
}

/* The session's last commit must have started first, as for a part, so no list is replaced
 * before it ran. A refused commit is not a fence: *fence is left as it was. */
Cons32DeviceStatus g2_driver_patch_commit(const Cons32G2Patch *patches, uint32_t count,
                                          uint32_t flags, uint32_t *fence, uint32_t *written)
{
    bool sleeps = g2_interrupts_enabled();
    bool was_free = false;
    if (g2_state.single_raster && (g2_raw_has_scene() || (flags & CONS32_G2_RAW_FLIP_SCENE))) {
        *written = 0;
        return CONS32_DEVICE_FAULT_UNAVAILABLE;
    }
    /* Keep at most thirteen trailing patches in the guard that writes
     * the frame flags, CONTROL and COMMIT. A BUSY retry writes no tail. */
    uint32_t tail = count % RUN_WORDS;
    if (tail > RUN_WORDS - 3u || (tail && program_limit() == 0xF0000000u)) {
        tail = 0;
    }
    Cons32DeviceStatus status;
    if (count > tail) {
        status = patch_runs(patches, count - tail, written);
        patches += count - tail;
    } else {
        *written = 0;
        status = writable();
    }
    uint32_t result[3];
    int32_t sent = 0;
    if (status == CONS32_DEVICE_OK && g2_state.single_raster && g2_state.raw &&
        !(flags & CONS32_G2_RAW_REPEAT) && program_limit() == 0xF0000000u &&
        !g2_state.probe_before && !g2_state.probe && g2_state.owner == program_task_id()) {
        sent = DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_RAW, (flags & CONS32_G2_RAW_FLIP_RASTER) != 0,
                             g2_state.epoch, (uint32_t)result);
        if (sent > 0) {
            gfx2_state.commit_seq = result[0];
            was_free = g2_state.free_running;
            g2_state.free_running = false;
            g2_state.writable = false;
        }
    }
    while (sent <= 0 && status == CONS32_DEVICE_OK) {
        g2_state.writable = false;
        status = commit_start(flags, &was_free, patches, tail);
        if (status != CONS32_DEVICE_BUSY || !sleeps) {
            break;
        }
        gfx_wait(CONS32_GFX_WAIT_NONE);
        status = CONS32_DEVICE_OK;
    }
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    *written = count;
    uint32_t stamp = gfx2_state.commit_seq;
    if (sent == 2) {
        gfx2_fences_observe(result[1], result[2]);
    } else {
        status = commit_settle(flags, was_free, sleeps);
        if (status == CONS32_DEVICE_OK) {
            gfx2_fences_note();
        }
    }
    if (status == CONS32_DEVICE_OK) {
        committed(stamp, flags);
        *fence = stamp;
    }
    return status;
}

Cons32DeviceStatus g2_driver_commit(uint32_t flags, uint32_t *fence)
{
    uint32_t written;
    return g2_driver_patch_commit(NULL, 0, flags, fence, &written);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
