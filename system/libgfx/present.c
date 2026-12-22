/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"

/* A hardware session's frames and presents (spec/abi/libgfx-v1.md): waiting for a vertical blank,
 * flipping a buffered page and revealing a hidden raster. session.c opens and closes the session
 * and runs these steps; pane and scene sessions answer here at once. */

static AevumDeviceStatus begin_wait_frame(bool sleeps)
{
    if (gfx_state.pane) {
        return gfx_pane_wait_frame(NULL);
    }
    if (gfx_state.scene) {
        return gfx_scene_wait_frame(NULL);
    }
    AevumDeviceStatus status = gfx_admit(sleeps);
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    if (GFX_V2()) {
        return gfx2_frame_begin();
    }
    gfx_job_begin(GFX_FRAME);
    gfx_state.job.epoch = *AEVUM_VIDEO_FRAME;
    return gfx_waiting(AEVUM_GFX_WAIT_FRAME);
}

AevumDeviceStatus gfx_wait_frame_begin(void)
{
    return begin_wait_frame(false);
}

static AevumDeviceStatus begin_present(bool sleeps)
{
    if (gfx_state.pane) {
        return gfx_pane_present(NULL);
    }
    AevumDeviceStatus status = gfx_admit(sleeps);
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    if (GFX_V2()) {
        return gfx2_present_begin();
    }
    gfx_job_begin(GFX_PRESENT);
    if (gfx_state.route == 0) {
        gfx_state.job.epoch = *AEVUM_VIDEO_FRAME;
        return gfx_waiting(AEVUM_GFX_WAIT_FRAME);
    }
    return AEVUM_DEVICE_PENDING;
}

AevumDeviceStatus gfx_present_begin(void)
{
    return begin_present(false);
}

AevumDeviceStatus gfx_frame_step(GfxJob *job)
{
    uint32_t frame = *AEVUM_VIDEO_FRAME;
    if (frame == job->epoch) {
        return gfx_waiting(AEVUM_GFX_WAIT_FRAME);
    }
    job->result = frame;
    return AEVUM_DEVICE_OK;
}

AevumDeviceStatus gfx_present_step(void)
{
    GfxJob *job = &gfx_state.job;
    if (gfx_state.route == 0) {
        return GFX_CURRENT() ? gfx_frame_step(job) : AEVUM_DEVICE_CONFLICT;
    }
    if (!job->admitted) {
        AevumDeviceStatus ready = gfx_guard(false);
        if (ready != AEVUM_DEVICE_OK) {
            return ready;
        }
        job->epoch = gfx_flip_count();
#if __AEVUM_PROFILE__
        AevumDeviceStatus written = gfx_write_word(AEVUM_RASTER_FLIP, gfx_state.route);
        if (written != AEVUM_DEVICE_OK) {
            return written;
        }
#else
        *AEVUM_RASTER_FLIP = gfx_state.route;
#endif
        job->admitted = true;
        return gfx_waiting(AEVUM_GFX_WAIT_FRAME);
    }

    uint32_t count = gfx_flip_count();
    uint32_t status = *AEVUM_RASTER_BUFFER_STATUS;
    if (!gfx_routing(status)) {
        return AEVUM_DEVICE_CONFLICT;
    }
    if (gfx_flip_count() != count) {
        return AEVUM_DEVICE_PENDING;
    }
    bool pending = (status & AEVUM_BUFFER_PENDING(gfx_state.route)) != 0;
    uint32_t front = gfx_front(status);
    if (pending && count == job->epoch && front == gfx_state.front) {
        return gfx_waiting(AEVUM_GFX_WAIT_FRAME);
    }
    if (pending || count != job->epoch + 1u || front == gfx_state.front) {
        return AEVUM_DEVICE_CONFLICT;
    }
    gfx_state.front = front;
    gfx_state.flips = count;
    gfx_damage_advance();
    job->result = count;
    return AEVUM_DEVICE_OK;
}

AevumDeviceStatus gfx_present(uint32_t *fence)
{
    if (fence && !gfx_word_pointer(fence)) {
        return AEVUM_DEVICE_INVALID;
    }
    if (gfx_state.pane) {
        return gfx_pane_present(fence);
    }
    AevumDeviceStatus status = begin_present(true);
    return status == AEVUM_DEVICE_PENDING ? gfx_run(NULL, fence) : status;
}

AevumDeviceStatus gfx_wait_frame(uint32_t *frame)
{
    if (frame && !gfx_word_pointer(frame)) {
        return AEVUM_DEVICE_INVALID;
    }
    if (gfx_state.pane) {
        return gfx_pane_wait_frame(frame);
    }
    if (gfx_state.scene) {
        return gfx_scene_wait_frame(frame);
    }
    AevumDeviceStatus status = begin_wait_frame(true);
    return status == AEVUM_DEVICE_PENDING ? gfx_run(NULL, frame) : status;
}

AevumDeviceStatus gfx_reveal(void)
{
    AevumDeviceStatus status = gfx_hardware_idle();
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    uint32_t enabled = gfx_irq_save();
    if (!GFX_CURRENT()) {
        status = AEVUM_DEVICE_CONFLICT;
    } else if (gfx_state.mode != 1u) {
        status = AEVUM_DEVICE_INVALID;
    } else {
        *AEVUM_MODE = 0;
        gfx_state.mode = 0;
    }
    gfx_irq_restore(enabled);
    return status;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
