/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"

/* Frames, fences and waits (spec/abi/libg2-v1.md#frames-fences-and-waits). A fence is a commit's
 * stamp, a COMMIT_SEQ value. The library commits only through g2_commit, which finishes the
 * PENDING span before it returns, so `settling` is false here and the shared fence code never
 * writes the device. Slot waits yield. STARTED can sleep only behind a full presentation latch. */

#define FOREVER 0xffffffffu

/* Whether the event has happened, or the commit that carried the stamp was discarded: by a
 * GRAPHICS_RELEASE, or with a refused set. The commit state is read before FRAME_COMMIT, so a
 * start between the two reads is seen as a start. (As poll in system/libgfx/v2_fence.c.) */
static Cons32DeviceStatus poll(uint32_t fence, uint32_t event)
{
    if (program_limit() == 0xF0000000u) {
        if (GFX2_REACHED(gfx2_state.base, fence)) {
            return CONS32_DEVICE_OK;
        }
        return DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_FENCE, fence, event != CONS32_G2_STARTED, 0);
    }
    uint32_t status = *CONS32_GFX2_STATUS;
    uint32_t commit = CONS32_GFX2_COMMIT_STATE(status);

    if (!gfx2_started(fence)) {
        bool live = commit == CONS32_GFX2_COMMIT_VALIDATING || commit == CONS32_GFX2_COMMIT_PENDING;
        return live ? CONS32_DEVICE_PENDING : CONS32_DEVICE_CONFLICT;
    }
    if (event == CONS32_G2_STARTED || gfx2_published(fence)) {
        return CONS32_DEVICE_OK;
    }
    return gfx2_list_error(status, fence) ? CONS32_DEVICE_INVALID : CONS32_DEVICE_PENDING;
}

/* A yield can end between blanks. Bound elapsed blanks, never the number of yields. */
Cons32DeviceStatus g2_slot_wait(bool sleeps)
{
    if (g2_state.probe_wait != NULL) {
        g2_state.probe_wait();
    }
    sleeps = sleeps && g2_interrupts_enabled();
    uint32_t first = *CONS32_VIDEO_FRAME;
    for (;;) {
        Cons32DeviceStatus status;
        if (program_limit() == 0xF0000000u && g2_state.owner == program_task_id() && g2_state.open &&
            !GFX2_REACHED(gfx2_state.base, gfx2_state.issued)) {
            status = DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_POLL, gfx2_state.issued, g2_state.epoch,
                                   GFX_POLL_SLOT);
        } else {
            status = g2_access();
            if (status == CONS32_DEVICE_OK) {
                status = poll(gfx2_state.issued, CONS32_G2_STARTED);
                if (status == CONS32_DEVICE_OK && gfx2_slot_busy()) {
                    status = CONS32_DEVICE_PENDING;
                }
            }
        }
        if (status != CONS32_DEVICE_PENDING) {
            return status;
        }
        if (!sleeps) {
            return CONS32_DEVICE_BUSY;
        }
        if (*CONS32_VIDEO_FRAME - first >= G2_SETTLE_FRAMES) {
            return CONS32_DEVICE_CONFLICT;
        }
        gfx_wait(CONS32_GFX_WAIT_NONE);
    }
}

static bool fence_issued(uint32_t fence)
{
    return GFX2_REACHED(gfx2_state.issued, fence) && GFX2_REACHED(fence, gfx2_state.base);
}

/* With interrupts off a wait that would sleep returns BUSY (the design's owner decision 5); a
 * poll, timeout 0, returns PENDING. */
Cons32DeviceStatus g2_frame_wait(uint32_t fence, uint32_t event, uint32_t timeout_ms)
{
    Cons32DeviceStatus status = g2_access();

    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    if ((event != CONS32_G2_STARTED && event != CONS32_G2_PUBLISHED) || !fence_issued(fence)) {
        return CONS32_DEVICE_INVALID;
    }
    /* A compact list commonly starts before the first wait. The guarded
     * poll covers both claim and epoch. Read the display clocks and
     * publication latch only if a sleep might actually be needed. */
    if (event == CONS32_G2_STARTED && g2_state.single_raster && program_limit() == 0xF0000000u &&
        !GFX2_REACHED(gfx2_state.base, fence)) {
        status = DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_POLL, fence, g2_state.epoch, 0);
        if (status != CONS32_DEVICE_PENDING || timeout_ms == 0) {
            return status;
        }
    }
    uint32_t deadline = *CONS32_VIDEO_FRAME + gfx_timeout_frames(timeout_ms);
    bool guarded = program_limit() == 0xF0000000u && !GFX2_REACHED(gfx2_state.base, fence);
    bool publication = timeout_ms == FOREVER && event == CONS32_G2_PUBLISHED;
    bool starting = event == CONS32_G2_STARTED && timeout_ms != 0;
    for (;;) {
        /* Both waits compare against the publication count from before the fence poll. */
        uint32_t published = publication || starting ? *CONS32_GFX2_FRAME_PUBLISHED : 0;
        bool blocked = starting && gfx2_start_blocked(published);
        if (guarded) {
            status = DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_POLL, fence, g2_state.epoch,
                                   event == CONS32_G2_PUBLISHED ? GFX_POLL_PUBLISHED : 0);
        } else {
            status = poll(fence, event);
        }
        if (status != CONS32_DEVICE_PENDING || timeout_ms == 0) {
            return status;
        }
        if (!g2_interrupts_enabled()) {
            return CONS32_DEVICE_BUSY;
        }
        if (timeout_ms != FOREVER && GFX2_REACHED(*CONS32_VIDEO_FRAME, deadline)) {
            return status;
        }
        if (blocked) {
            g2_state.graphics_wait(published);
        } else if (publication) {
            g2_wait_publication(published);
        } else {
            gfx_wait(starting ? CONS32_GFX_WAIT_NONE : CONS32_GFX_WAIT_FRAME);
        }
        if (!guarded) {
            status = g2_access();
            if (status != CONS32_DEVICE_OK) {
                return status;
            }
        }
    }
}

/* The frame in flight as the frame builder reports it, and the last submit's counts. */
Cons32DeviceStatus g2_frame_status(Cons32G2Frame *out)
{
    Cons32DeviceStatus status = g2_access();
    Cons32GfxFrame frame;

    if (status == CONS32_DEVICE_OK && !g2_word_buffer(out, sizeof(*out))) {
        status = CONS32_DEVICE_INVALID;
    }
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    gfx2_frame_status(&frame);
    out->state = frame.state;
    out->issued = frame.issued;
    out->started = frame.started;
    out->published = frame.published;
    out->cost = frame.cost;
    out->remaining = frame.remaining;
    out->deferred = frame.deferred;
    out->passes = g2_state.submit.passes;
    out->commands = g2_state.submit.commands;
    out->transfers = g2_state.submit.transfers;
    out->submit_cost = g2_state.submit.cost;
    out->text_bytes = g2_state.submit.text_bytes;
    out->bank_words = g2_state.submit.bank_words;
    out->refusal = g2_state.submit.refusal;
    return CONS32_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
