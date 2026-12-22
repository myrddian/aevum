/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "v2_hold.h"

#include <string.h>

/* LIBGFX v3's frame calls (spec/abi/libgfx-v3.md#new-calls): gfx_flush, gfx_frame_wait and
 * gfx_frame_status, on both drivers. Under the V2 driver a fence is a commit's stamp. Under the
 * V1 driver the drawing is already done, a fence is the FRAME count at the flush (ruling L15),
 * and a flush with AEVUM_GFX_FLIP admits the present of gfx_present_begin, which
 * gfx_frame_wait or gfx_step then finishes. */

#define FRAMES_PER_SECOND 60u
#define NO_LIMIT 0xffffffffu

typedef struct {
    uint32_t issued; /* FRAME at the last flush */
    uint32_t published; /* the last fence seen published */
    bool flip; /* the last flush admitted a present that has not been seen to finish */
} FrameFences;

static FrameFences v1;

/* A session's fences start at its open: a fence from an earlier session is not this one's, and
 * the first is the FRAME count then, started and published. */
void gfx_frame_fences_reset(void)
{
    v1.issued = *AEVUM_VIDEO_FRAME;
    v1.published = v1.issued;
    v1.flip = false;
}

/* Whole vertical blanks that cover timeout_ms, without a product that passes 2^32. */
uint32_t gfx_timeout_frames(uint32_t timeout_ms)
{
    uint32_t seconds = timeout_ms / 1000u;
    uint32_t rest = timeout_ms % 1000u;

    return seconds * FRAMES_PER_SECOND + (rest * FRAMES_PER_SECOND + 999u) / 1000u;
}

/* The frame calls need a hardware or scene session of the caller's. */
static AevumDeviceStatus session(void)
{
    if (gfx_access() != AEVUM_DEVICE_OK || !gfx_state.opened) {
        return AEVUM_DEVICE_INVALID;
    }
    if (GFX_V2()) {
        return gfx_state.scene ? gfx_scene_owned() : gfx2_recover(false);
    }
    return gfx_state.pane ? AEVUM_GFX_REFUSED : AEVUM_DEVICE_OK;
}

/* Whether the flush's present is still the admitted operation. */
static bool v1_flipping(void)
{
    if (v1.flip && gfx_state.job.kind != GFX_PRESENT) {
        v1.flip = false;
    }
    return v1.flip;
}

/* A fence is published once its flip is done and a vertical blank has passed since the flush. */
static bool v1_published(uint32_t fence)
{
    if (fence == v1.issued && v1_flipping()) {
        return false;
    }
    return *AEVUM_VIDEO_FRAME != fence;
}

static AevumDeviceStatus v1_flush(uint32_t flags, uint32_t *fence)
{
    if (v1_published(v1.issued)) {
        v1.published = v1.issued;
    }
    uint32_t frame = *AEVUM_VIDEO_FRAME;
    if ((flags & AEVUM_GFX_FLIP) != 0) {
        AevumDeviceStatus status = gfx_present_begin();
        if (status != AEVUM_DEVICE_PENDING) {
            return status;
        }
        v1.flip = true;
    } else {
        AevumDeviceStatus status = session();
        if (status != AEVUM_DEVICE_OK) {
            return status;
        }
    }
    v1.issued = frame;
    if (fence) {
        *fence = frame;
    }
    return AEVUM_DEVICE_OK;
}

/* Steps the flush's present once. PENDING leaves it admitted. */
static AevumDeviceStatus v1_flip_step(void)
{
    AevumDeviceStatus status = gfx_step(NULL, 0, NULL);

    if (status != AEVUM_DEVICE_PENDING) {
        v1.flip = false;
    }
    return status;
}

static AevumDeviceStatus v1_wait(uint32_t fence, uint32_t event, uint32_t timeout_ms)
{
    if (!GFX2_REACHED(v1.issued, fence)) {
        return AEVUM_DEVICE_INVALID;
    }
    if (event == AEVUM_GFX_FRAME_STARTED) {
        return AEVUM_DEVICE_OK;
    }
    uint32_t deadline = *AEVUM_VIDEO_FRAME + gfx_timeout_frames(timeout_ms);
    for (;;) {
        uint32_t wait = AEVUM_GFX_WAIT_FRAME;
        if (v1_flipping()) {
            AevumDeviceStatus status = v1_flip_step();
            if (status < 0) {
                return status;
            }
            wait = gfx_state.job.wait;
        }
        if (v1_published(fence)) {
            return AEVUM_DEVICE_OK;
        }
        if (timeout_ms == 0 || __builtin_rdctx(7) == 0 ||
            (timeout_ms != NO_LIMIT && GFX2_REACHED(*AEVUM_VIDEO_FRAME, deadline))) {
            return AEVUM_DEVICE_PENDING;
        }
        gfx_wait(wait);
    }
}

/* Ruling L15: running while the renderer or the Blitter is busy, the fences as FRAME values,
 * no cost, and the last scene's sprite results from the V1 registers. */
static void v1_status(AevumGfxFrame *out)
{
    bool busy = (*AEVUM_VIDEO_STATUS & 3u) == GFX_RENDER_BUSY || gfx_blitter_busy();
    uint32_t sprites = *AEVUM_VIDEO_SPRITE_RESULT;

    if (v1_published(v1.issued)) {
        v1.published = v1.issued;
    }
    memset(out, 0, sizeof(*out));
    out->state = busy ? 1u : 0u;
    out->issued = v1.issued;
    out->started = v1.issued;
    out->published = v1.published;
    out->sprites_drawn = sprites & 0xFFu;
    out->sprites_dropped = (sprites >> 16) & 0xFFu;
    out->samples = *AEVUM_VIDEO_SPRITE_SAMPLES;
}

/* A pane session marks its damage, as gfx_present does there. */
AevumDeviceStatus gfx_flush(uint32_t flags, uint32_t *fence)
{
    if (flags > AEVUM_GFX_FLIP || (fence && !gfx_word_pointer(fence))) {
        return AEVUM_DEVICE_INVALID;
    }
    if (gfx_state.pane) {
        return gfx_pane_present(fence);
    }
    if (GFX_V2()) {
        AevumDeviceStatus status = gfx_idle();
        return status == AEVUM_DEVICE_OK ? gfx2_flush(flags, fence) : status;
    }
    return v1_flush(flags, fence);
}

AevumDeviceStatus gfx_frame_wait(uint32_t fence, uint32_t event, uint32_t timeout_ms)
{
    if ((event != AEVUM_GFX_FRAME_STARTED && event != AEVUM_GFX_FRAME_PUBLISHED) ||
        (timeout_ms > 0x7fffffffu && timeout_ms != NO_LIMIT)) {
        return AEVUM_DEVICE_INVALID;
    }
    AevumDeviceStatus status = session();
    if (status != AEVUM_DEVICE_OK) {
        /* A fence from before the handover cannot be waited on in the new epoch. */
        return status == AEVUM_DEVICE_BUSY ? AEVUM_DEVICE_CONFLICT : status;
    }
    if (GFX_V2()) {
        return gfx2_queue_wait(fence, event, timeout_ms);
    }
    return v1_wait(fence, event, timeout_ms);
}

AevumDeviceStatus gfx_frame_status(AevumGfxFrame *out)
{
    if (!gfx_word_buffer(out, sizeof(*out))) {
        return AEVUM_DEVICE_INVALID;
    }
    AevumDeviceStatus status = session();
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    if (GFX_V2()) {
        gfx2_frame_status(out);
    } else {
        v1_status(out);
    }
    return AEVUM_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
