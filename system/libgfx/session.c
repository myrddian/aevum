/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"

#include <aevum_gfx2.h>
#include <string.h>

bool gfx_single_raster(void)
{
    return GFX_V2() && gfx_state.single_raster;
}

static void save_controls(void)
{
    gfx_state.saved.mode = *AEVUM_MODE;
    gfx_state.saved.raster = *AEVUM_VIDEO_RASTER;
    if (gfx_single_raster()) {
        return;
    }
    gfx_state.saved.control = *AEVUM_PRESENT_CONTROL;
    gfx_state.saved.origin = *AEVUM_PRESENT_ORIGIN;
    gfx_state.saved.clip_origin = *AEVUM_PRESENT_CLIP_ORIGIN;
    gfx_state.saved.clip_size = *AEVUM_PRESENT_CLIP_SIZE;
    gfx_state.saved.key = *AEVUM_PRESENT_KEY;
}

static void restore_controls(void)
{
    if (gfx_single_raster()) {
        *AEVUM_VIDEO_RASTER = gfx_state.saved.raster;
        *AEVUM_MODE = gfx_state.saved.mode;
        return;
    }
    *AEVUM_PRESENT_CONTROL = gfx_state.saved.control;
    *AEVUM_PRESENT_ORIGIN = gfx_state.saved.origin;
    *AEVUM_PRESENT_CLIP_ORIGIN = gfx_state.saved.clip_origin;
    *AEVUM_PRESENT_CLIP_SIZE = gfx_state.saved.clip_size;
    *AEVUM_PRESENT_KEY = gfx_state.saved.key;
    *AEVUM_GLYPH_CONTROL = 0;
    gfx_regions_reset();
    *AEVUM_VIDEO_RASTER = gfx_state.saved.raster;
    *AEVUM_MODE = gfx_state.saved.mode;
}

/* For the V2 driver's close and its failed open (v2_session.c). */
void gfx_controls_restore(void)
{
    restore_controls();
}

AevumDeviceStatus gfx_waiting(uint32_t wait)
{
    gfx_state.job.wait = wait;
    return AEVUM_DEVICE_PENDING;
}

static void set_raster(uint32_t mode, uint32_t flags)
{
    bool high = mode == AEVUM_GFX_BUFFERED_1024 || mode == AEVUM_GFX_DIRECT_1024;
    bool direct = mode == AEVUM_GFX_DIRECT_1024 || mode == AEVUM_GFX_DIRECT_640;

    gfx_state.raster = high ? 1u : 0u;
    gfx_state.mode = 0;
    if (flags & AEVUM_GFX_HIDDEN) {
        gfx_state.mode = 1u;
    } else if (flags & AEVUM_GFX_TEXT_OVERLAY) {
        gfx_state.mode = 2u;
    }
    gfx_state.route = direct ? 0u : (high ? AEVUM_BUFFER_1024 : AEVUM_BUFFER_640);
    gfx_state.width = high ? 1024u : 640u;
    gfx_state.height = high ? 768u : 480u;
    gfx_state.raster_base = high ? (uint32_t)AEVUM_HIRES_FRAMEBUFFER : (uint32_t)AEVUM_FRAMEBUFFER;
}

/* A scene session joins the owner's set without taking a hardware claim. */
static AevumDeviceStatus open_scene(uint32_t requested)
{
    uint32_t driver = gfx_driver_detect();
    AevumDeviceStatus status = gfx_scene_open(requested);
    if (status == AEVUM_DEVICE_OK) {
        gfx_state.driver = driver;
        if (GFX_V2()) {
            gfx2_lease_open();
        }
    }
    return status;
}

/* After the argument checks a hardware session reads SYSTEM_FEATURES and binds its driver. The
 * claim and the saved controls are the same under both. A pane session binds no driver. */
AevumDeviceStatus gfx_open_begin(uint32_t mode, uint32_t flags)
{
    if (!gfx2_target_allowed()) {
        return AEVUM_DEVICE_FAULT_UNAVAILABLE;
    }
    uint32_t requested = mode;
    if (mode == AEVUM_GFX_DEFAULT) {
        mode = AEVUM_GFX_BUFFERED_1024;
    }
    if (mode > AEVUM_GFX_DIRECT_640 || flags > AEVUM_GFX_HIDDEN ||
        (flags && (mode == AEVUM_GFX_BUFFERED_1024 || mode == AEVUM_GFX_DIRECT_1024))) {
        return AEVUM_DEVICE_INVALID;
    }
    if (gfx_state.owner != 0 || __builtin_rdctx(7) == 0) {
        return AEVUM_DEVICE_BUSY;
    }
    if (SceneLessee() == TaskId()) {
        return open_scene(requested);
    }
    if (gfx_pane_console()) {
        return gfx_pane_open(requested);
    }
    uint32_t driver = gfx_driver_detect();
    bool single_raster = driver == AEVUM_GFX_DRIVER_V2 && (*AEVUM_GFX2_STATUS & AEVUM_GFX2_INLINE_CP);
    if (single_raster && flags == AEVUM_GFX_TEXT_OVERLAY) {
        return AEVUM_DEVICE_FAULT_UNAVAILABLE;
    }
    AevumDeviceStatus claim = GraphicsAcquire();
    if (claim != AEVUM_DEVICE_OK) {
        return claim;
    }

    gfx_state.owner = TaskId();
    gfx_state.driver = driver;
    gfx_state.single_raster = single_raster;
    gfx_state.text_step = gfx_text_step;
    set_raster(mode, flags);
    gfx_frame_fences_reset();
    gfx_job_begin(GFX_OPEN);
    uint32_t enabled = gfx_irq_save();
    save_controls();
    if (driver == AEVUM_GFX_DRIVER_V2) {
        AevumDeviceStatus begun = gfx2_open(mode);
        gfx_irq_restore(enabled);
        return begun;
    }
    gfx_release_keeping_scene();
    gfx_state.job.epoch = *AEVUM_VIDEO_FRAME;
    gfx_irq_restore(enabled);
    return gfx_waiting(AEVUM_GFX_WAIT_FRAME);
}

static AevumDeviceStatus open_step(void)
{
    GfxJob *job = &gfx_state.job;
    if (*AEVUM_VIDEO_FRAME == job->epoch) {
        return gfx_waiting(AEVUM_GFX_WAIT_FRAME);
    }
    if (job->phase == 0) {
        if (*AEVUM_RASTER_BUFFER_CONTROL != 0 || (*AEVUM_RASTER_BUFFER_STATUS & 0x303u) ||
            (*AEVUM_DISPLAY_COPPER_STATUS & AEVUM_COPPER_ENABLE)) {
            return AEVUM_DEVICE_CONFLICT;
        }
        if (gfx_blitter_busy()) {
            return gfx_waiting(AEVUM_GFX_WAIT_BLIT);
        }

        *AEVUM_VIDEO_RASTER = gfx_state.raster;
        *AEVUM_MODE = gfx_state.mode;
        *AEVUM_PRESENT_CONTROL = 0;
        *AEVUM_GLYPH_CONTROL = 0;
        gfx_regions_reset();
        *AEVUM_RASTER_BUFFER_CONTROL = gfx_state.route;
        job->epoch = *AEVUM_VIDEO_FRAME;
        job->phase = 1;
        return gfx_waiting(AEVUM_GFX_WAIT_FRAME);
    }

    uint32_t count = gfx_flip_count();
    uint32_t status = *AEVUM_RASTER_BUFFER_STATUS;
    if (!gfx_routing(status) || (status & AEVUM_BUFFER_PENDING(gfx_state.route)) ||
        gfx_flip_count() != count) {
        return AEVUM_DEVICE_CONFLICT;
    }
    gfx_state.front = gfx_front(status);
    gfx_state.flips = count;
    gfx_state.clip = gfx_box(0, 0, gfx_state.width, gfx_state.height);
    gfx_damage_reset();
    gfx_copper_reset();
    gfx_scene_reset();
    gfx_state.logic = AEVUM_GFX_REPLACE;
    gfx_state.queue_open = false;
    gfx_state.queue_handle = 0;
    gfx_state.opened = true;
    return AEVUM_DEVICE_OK;
}

AevumDeviceStatus gfx_close_begin(void)
{
    if (gfx_state.pane) {
        return gfx_pane_close();
    }
    if (gfx_state.scene) {
        AevumDeviceStatus closed = gfx_scene_close();
        if (closed == AEVUM_DEVICE_OK) {
            gfx_state.driver = 0;
        }
        return closed;
    }
    if (gfx_access() != AEVUM_DEVICE_OK) {
        return AEVUM_DEVICE_INVALID;
    }
    if (gfx_state.job.kind == GFX_CLOSE || (GFX_V2() && __builtin_rdctx(7) == 0)) {
        return AEVUM_DEVICE_BUSY;
    }

    gfx_prepared_reset();
    if (GFX_V2()) {
        return gfx2_close();
    }
    gfx_queue_close_seq();
    gfx_job_begin(GFX_CLOSE);
    uint32_t enabled = gfx_irq_save();
    gfx_release_keeping_scene();
    restore_controls();
    gfx_state.job.epoch = *AEVUM_VIDEO_FRAME;
    gfx_irq_restore(enabled);
    return gfx_waiting(AEVUM_GFX_WAIT_FRAME);
}

static AevumDeviceStatus close_step(void)
{
    if (*AEVUM_VIDEO_FRAME == gfx_state.job.epoch) {
        return gfx_waiting(AEVUM_GFX_WAIT_FRAME);
    }
    if (gfx_blitter_busy()) {
        return gfx_waiting(AEVUM_GFX_WAIT_BLIT);
    }

    memset(gfx_state.bitmaps, 0, sizeof(gfx_state.bitmaps));
    gfx_atlas_reset();
    gfx_state.opened = false;
    gfx_state.owner = 0;
    gfx_state.driver = 0;
    return AEVUM_DEVICE_OK;
}

AevumDeviceStatus gfx_session_step(void)
{
    GfxJob *job = &gfx_state.job;
    /* Pane and scene sessions end these operations at once, so a detached session that steps
     * one is the V2 driver's. */
    if (gfx_state.detached) {
        return gfx2_session_step();
    }
    if (job->kind == GFX_FRAME) {
        return gfx_frame_step(job);
    }

    uint32_t enabled = gfx_irq_save();
    AevumDeviceStatus status;
    if (job->kind == GFX_OPEN) {
        status = open_step();
        if (status < 0) {
            gfx_release_keeping_scene();
            restore_controls();
            gfx_state.owner = 0;
            gfx_state.driver = 0;
        }
    } else if (job->kind == GFX_CLOSE) {
        status = close_step();
    } else {
        status = gfx_present_step();
    }
    gfx_irq_restore(enabled);
    return status;
}

AevumDeviceStatus gfx_open(uint32_t mode, uint32_t flags)
{
    AevumDeviceStatus status = gfx_open_begin(mode, flags);
    return status == AEVUM_DEVICE_PENDING ? gfx_run(NULL, NULL) : status;
}

AevumDeviceStatus gfx_close(void)
{
    AevumDeviceStatus status = gfx_close_begin();
    return status == AEVUM_DEVICE_PENDING ? gfx_run(NULL, NULL) : status;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
