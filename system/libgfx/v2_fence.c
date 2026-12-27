/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"
#include "v2_hold.h"

#include <aevum_gfx2.h>
#include <string.h>

/* The renderer and the display advance independently. Each exposes the last
 * commit it consumed, including when more than one event occurred between polls. */
bool gfx2_slot_busy(void)
{
    uint32_t commit = AEVUM_GFX2_COMMIT_STATE(*AEVUM_GFX2_STATUS);
    return commit == AEVUM_GFX2_COMMIT_VALIDATING || commit == AEVUM_GFX2_COMMIT_PENDING;
}

/* A stamp at or before the base was not issued by this session's commits: nothing waits on it. */
static bool before_session(uint32_t stamp)
{
    return GFX2_REACHED(gfx2_state.base, stamp);
}

bool gfx2_started(uint32_t stamp)
{
    if (before_session(stamp)) {
        return true;
    }
    return GFX2_REACHED(*AEVUM_GFX2_FRAME_COMMIT, stamp);
}

bool gfx2_published(uint32_t stamp)
{
    return before_session(stamp) || GFX2_REACHED(*AEVUM_GFX2_PUBLISHED_COMMIT, stamp);
}

/* The single-walker device can discover an error after a frame starts. An older
 * result may still await publication, so compare its stamp before reporting failure. */
bool gfx2_list_error(uint32_t status, uint32_t stamp)
{
    return (status & AEVUM_GFX2_INLINE_CP) && (status & AEVUM_GFX2_LIST_ERROR) &&
           *AEVUM_GFX2_FRAME_COMMIT == stamp;
}

/* Whether the event has happened, or the commit that carried the stamp was discarded: by a
 * GRAPHICS_RELEASE, or with a refused set. The commit state is read before FRAME_COMMIT, so a
 * start between the two reads is seen as a start. */
static AevumDeviceStatus poll(uint32_t stamp, uint32_t event)
{
    if (program_limit() == 0xF0000000u) {
        if (GFX2_REACHED(gfx2_state.base, stamp)) {
            return AEVUM_DEVICE_OK;
        }
        return DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_FENCE, stamp, event != AEVUM_GFX_FRAME_STARTED, 0);
    }
    uint32_t status = *AEVUM_GFX2_STATUS;
    uint32_t commit = AEVUM_GFX2_COMMIT_STATE(status);

    if (!gfx2_started(stamp)) {
        bool live = commit == AEVUM_GFX2_COMMIT_VALIDATING || commit == AEVUM_GFX2_COMMIT_PENDING;
        return live ? AEVUM_DEVICE_PENDING : AEVUM_DEVICE_CONFLICT;
    }
    if (event == AEVUM_GFX_FRAME_STARTED || gfx2_published(stamp)) {
        return AEVUM_DEVICE_OK;
    }
    return gfx2_list_error(status, stamp) ? AEVUM_DEVICE_INVALID : AEVUM_DEVICE_PENDING;
}

/* Sample PUBLISHED, then STARTED, then poll the fence. A full presentation latch
 * and a running frame rule out another start until publication. The difference
 * wraps modulo 2^32. A publication racing either read makes GraphicsWait return
 * immediately. Sampling STARTED after the poll could count the very start we want. */
bool gfx2_start_blocked(uint32_t published)
{
    return *AEVUM_GFX2_FRAME_STARTED - published == 2u &&
           (*AEVUM_IRQ_ENABLE & AEVUM_IRQ_FRAME_PUBLISHED) != 0 &&
           !(*AEVUM_GFX2_STATUS & AEVUM_GFX2_INLINE_CP);
}

typedef uint32_t (*GraphicsWaitFn)(uint32_t published);
static GraphicsWaitFn graphics_wait;

/* Keep older kernels loadable. LIBG2 already resolves this export at open. */
static void wait_capacity(uint32_t published)
{
    if (graphics_wait == NULL) {
        graphics_wait = (GraphicsWaitFn)SymLookup("GraphicsWait");
    }
    if (graphics_wait != NULL) {
        graphics_wait(published);
    } else {
        gfx_wait(AEVUM_GFX_WAIT_NONE);
    }
}

AevumDeviceStatus gfx2_wait(uint32_t stamp, uint32_t event, uint32_t timeout_ms)
{
    if (!GFX2_REACHED(gfx2_state.issued, stamp) || !GFX2_REACHED(stamp, gfx2_state.base)) {
        return AEVUM_DEVICE_INVALID;
    }
    bool combined = gfx_state.opened && GFX_V2() && !gfx_state.scene &&
                    !GFX2_REACHED(gfx2_state.base, stamp) && program_limit() == 0xF0000000u;
    bool timed = timeout_ms != 0 && timeout_ms != 0xffffffffu;
    uint32_t deadline = timed ? *AEVUM_VIDEO_FRAME + gfx_timeout_frames(timeout_ms) : 0;
    bool starting = event == AEVUM_GFX_FRAME_STARTED && timeout_ms != 0;
    for (;;) {
        bool quick = combined && !gfx2_state.settling;
        AevumDeviceStatus status;
        if (quick) {
            status = gfx2_session_poll(stamp, event);
            if (status != AEVUM_DEVICE_PENDING || !timeout_ms) {
                return status;
            }
        } else if (GFX_V2() && gfx_state.opened && !gfx2_route_current()) {
            /* The device clears ONCE with a list error, which would pass for a lost display. */
            return gfx2_list_error(*AEVUM_GFX2_STATUS, stamp) ? AEVUM_DEVICE_INVALID
                                                              : AEVUM_DEVICE_CONFLICT;
        }
        uint32_t published = starting ? *AEVUM_GFX2_FRAME_PUBLISHED : 0;
        bool blocked = starting && gfx2_start_blocked(published);
        if (quick && blocked) {
            /* A start may have filled the latch since the quick poll. */
            status = gfx2_session_poll(stamp, event);
        } else if (!quick) {
            status = gfx2_commit_settle();
            if (status == AEVUM_DEVICE_OK || status == AEVUM_DEVICE_PENDING) {
                status = poll(stamp, event);
            }
        }
        if (status != AEVUM_DEVICE_PENDING || timeout_ms == 0 || !GFX_CAN_SLEEP()) {
            return status;
        }
        if (timed && GFX2_REACHED(*AEVUM_VIDEO_FRAME, deadline)) {
            return status;
        }
        if (gfx2_state.settling) {
            gfx_wait(AEVUM_GFX_WAIT_NONE);
        } else if (blocked) {
            wait_capacity(published);
            if (!gfx2_route_current()) {
                return AEVUM_DEVICE_CONFLICT;
            }
        } else {
            gfx_wait(starting ? AEVUM_GFX_WAIT_NONE : AEVUM_GFX_WAIT_FRAME);
        }
    }
}

/* Waits for the frame state IDLE. With STOP set the device then holds no lock.
 *
 * Precondition: STOP is set and no commit can start a frame, as after a GRAPHICS_RELEASE or once
 * the session's last fence is published. The state is sampled once per WaitFrame, so with STOP
 * clear a frame may start and complete between two samples, and an IDLE reading would not mean
 * that the device stays idle. The open's step makes the same test after its own release
 * (v2_session.c); a caller elsewhere must set STOP first, as gfx_list_stop will. */
AevumDeviceStatus gfx2_idle(void)
{
    while (AEVUM_GFX2_COMMIT_STATE(*AEVUM_GFX2_STATUS) == AEVUM_GFX2_COMMIT_VALIDATING) {
        if (!GFX_CAN_SLEEP()) {
            return AEVUM_DEVICE_BUSY;
        }
        gfx_wait(AEVUM_GFX_WAIT_NONE);
    }
    while (AEVUM_GFX2_FRAME_STATE(*AEVUM_GFX2_STATUS) != AEVUM_GFX2_FRAME_IDLE) {
        if (!GFX_CAN_SLEEP()) {
            return AEVUM_DEVICE_BUSY;
        }
        gfx_wait(AEVUM_GFX_WAIT_FRAME);
    }
    return AEVUM_DEVICE_OK;
}

/* A result awaiting presentation, an executing list and a queued list may
 * belong to this session. Ignore intervening stamps issued by another session. */
void gfx2_fences_note(void)
{
    uint32_t published = *AEVUM_GFX2_PUBLISHED_COMMIT;
    gfx2_fences_observe(published, *AEVUM_GFX2_FRAME_COMMIT);
}

void gfx2_fences_observe(uint32_t published, uint32_t started)
{
    uint32_t stamps[3] = {gfx2_state.oldest, gfx2_state.prior, gfx2_state.issued};

    for (uint32_t i = 0; i < 3u; i++) {
        if (GFX2_REACHED(started, stamps[i])) {
            gfx2_state.started = stamps[i];
        }
        if (GFX2_REACHED(published, stamps[i])) {
            gfx2_state.published = stamps[i];
        }
    }
}

void gfx2_frame_status(AevumGfxFrame *out)
{
    uint32_t status = *AEVUM_GFX2_STATUS;

    gfx2_fences_note();
    memset(out, 0, sizeof(*out));
    out->state = AEVUM_GFX2_FRAME_STATE(status);
    out->issued = gfx2_state.issued;
    out->started = gfx2_state.started;
    out->published = gfx2_state.published;
    out->cost = *AEVUM_GFX2_FRAME_COST;
    out->remaining = *AEVUM_GFX2_FRAME_REMAINING;
    out->deferred = (status & AEVUM_GFX2_DEFERRED) != 0 ? 1u : 0u;
    out->sprites_drawn = gfx2_state.sprites_drawn;
    out->sprites_dropped = gfx2_state.sprites_dropped;
    out->samples = gfx2_state.samples;
    out->streamed = gfx2_state.streamed;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
