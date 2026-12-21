/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "v2_hold.h"
#include "../include/address_limit.h"

#include <cons32_gfx2.h>
#include <string.h>

/* Sessions under the V2 driver (spec/abi/libgfx-v3.md#the-calls-under-the-v2-driver): open,
 * close, present and wait_frame as operations that gfx_step advances without sleeping. session.c
 * takes the kernel claim and saves the presentation controls before gfx2_open, as it does for
 * the V1 driver. */

static bool direct(void)
{
    return gfx_state.route == 0;
}

/* A release clears ONCE. A kernel bind frame sets it again, but belongs to another
 * graphics epoch. Only a fresh call with interrupts enabled may rebuild the session. */
bool gfx2_route_current(void)
{
    if (gfx_state.scene) {
        return gfx_scene_owned() == CONS32_DEVICE_OK &&
               (*CONS32_GFX2_CONTROL & CONS32_GFX2_ONCE) != 0;
    }
    if (gfx_state.opened && program_limit() == 0xF0000000u) {
        return gfx2_session_current();
    }
    if ((*CONS32_GFX2_CONTROL & CONS32_GFX2_ONCE) == 0 ||
        *CONS32_VIDEO_RASTER != gfx_state.raster || *CONS32_MODE != gfx_state.mode) {
        return false;
    }
    return !gfx_state.opened || gfx2_epoch_current();
}

static Cons32DeviceStatus waiting(void)
{
    return gfx_waiting(GFX2_WAIT_HINT());
}

/* One poll of a fence's event, which also runs the PENDING span of a commit begun by a step. A
 * display taken from the session is a conflict at once: a GRAPHICS_RELEASE inside a commit's copy
 * window leaves the commit state VALIDATING until the window ends. */
static Cons32DeviceStatus await(uint32_t stamp, uint32_t event)
{
    /* gfx2_wait checks a live session itself before each poll. */
    if (!gfx_state.opened && !gfx2_route_current()) {
        return CONS32_DEVICE_CONFLICT;
    }
    Cons32DeviceStatus status = gfx2_wait(stamp, event, 0);

    return status == CONS32_DEVICE_PENDING ? waiting() : status;
}

/* The working set the session draws through: the frame descriptor naming the raster pair, 1024
 * x 768 when high, and the two raster surfaces. Earlier sessions' surfaces are withdrawn: the
 * owner's, and the scene's when no lessee holds them, with the five programs of slots 160 to 164
 * written for the session's scenes. The caller holds interrupts off. */
static void bind_set(bool high)
{
    uint32_t surface[CONS32_GFX2_SLOT_WORDS] = {
        0, gfx_state.width | gfx_state.height << 16, gfx_state.width,
        GFX2_SURFACE_WORD3(GFX2_FORMAT_8BPP, GFX2_ROLE_RASTER_BACK)};
    bool single_raster = gfx_single_raster();
    bool leased = !single_raster && SceneLessee() != 0;
    uint32_t last = leased ? GFX2_SLOT_SCENE_SURFACES : GFX2_SLOT_SPRITES;

    if (leased && CONS32_GFX2_SLOT(GFX2_SLOT_FRAME)[GFX2_FRAME_FLAGS] != 0) {
        gfx2_owner_reopen();
    } else {
        gfx2_set_init(GFX2_FRAME_RASTER_VALID | (single_raster ? 0u : GFX2_FRAME_SCENE_VALID));
    }
    if (!high) {
        CONS32_GFX2_SLOT(GFX2_SLOT_FRAME)[0] = GFX2_RASTER_640_0;
        CONS32_GFX2_SLOT(GFX2_SLOT_FRAME)[1] = GFX2_RASTER_640_1;
    }
    for (uint32_t slot = GFX2_SLOT_OWNER_SURFACES; slot < last; slot++) {
        CONS32_GFX2_SLOT(slot)[3] = 0;
    }
    gfx2_slot_write(GFX2_SLOT_RASTER, surface);
    surface[3] = GFX2_SURFACE_WORD3(GFX2_FORMAT_8BPP, GFX2_ROLE_RASTER_FRONT);
    gfx2_slot_write(GFX2_SLOT_RASTER_FRONT, surface);
    if (!leased && !single_raster) {
        gfx2_programs_write();
    }
}

/* The display the session shows, RASTER and the presentation controls as the V1 open leaves
 * them, and its working set. The caller holds interrupts off. */
static void bind_display(uint32_t mode)
{
    *CONS32_VIDEO_RASTER = gfx_state.raster;
    *CONS32_MODE = gfx_state.mode;
    if (!gfx_single_raster()) {
        *CONS32_PRESENT_CONTROL = 0;
        *CONS32_GLYPH_CONTROL = 0;
        gfx_regions_reset();
    }
    bind_set(mode == CONS32_GFX_BUFFERED_1024 || mode == CONS32_GFX_DIRECT_1024);
}

/* Kernel bind frames leave both banks zero. Keep the RAM batch, queue, page sync,
 * scene record and Copper moves. Device residency and every old fence are stale. */
void gfx2_rebind(void)
{
    gfx2_flight_reset();
    gfx2_residency_reset();
    gfx2_scene_surfaces_reset();
    gfx2_stores_reset();
    gfx2_rowtabs_forget();
    bind_set(gfx_state.width == 1024u);
    gfx2_state.sprites_stale = true;
}

static void session_opened(void)
{
    gfx_state.front = CONS32_GFX2_RASTER_FRONT(*CONS32_GFX2_STATUS);
    gfx_state.flips = 0;
    gfx_state.presents = 0;
    gfx_state.clip = gfx_box(0, 0, gfx_state.width, gfx_state.height);
    gfx_damage_reset();
    gfx_copper_reset();
    gfx_scene_reset();
    gfx_state.logic = CONS32_GFX_REPLACE;
    gfx_state.queue_open = false;
    gfx_state.queue_handle = 0;
    gfx_state.opened = true;
    gfx2_hold_open();
}

/* GRAPHICS_RELEASE stops the device and discards a commit that has not started, an earlier
 * owner's or a scene lessee's. A frame in flight still completes, and the open waits for it. The
 * batch starts empty here, so a close that cancels the open finds nothing to flush. */
Cons32DeviceStatus gfx2_open(uint32_t mode)
{
    *CONS32_GRAPHICS_RELEASE = 1;
    gfx_state.detached = true;
    gfx_state.text_step = gfx2_text_step;
    gfx2_batch_reset();
    gfx2_upload_init();
    gfx2_stage_reset();
    gfx2_queue_reset();
    gfx2_scene_reset();
    gfx2_sync_reset();
    gfx_state.job.index = mode;
    return gfx_waiting(CONS32_GFX_WAIT_NONE);
}

/* Phase 0 waits for the frame state IDLE and binds the display, phase 1 commits one empty frame
 * and phase 2 waits for its publication, which shows the session's pages. */
static Cons32DeviceStatus open_step(GfxJob *job)
{
    Cons32DeviceStatus status;

    if (job->phase == 0) {
        if (gfx2_slot_busy()) {
            return gfx_waiting(CONS32_GFX_WAIT_NONE);
        }
        if (CONS32_GFX2_FRAME_STATE(*CONS32_GFX2_STATUS) != CONS32_GFX2_FRAME_IDLE) {
            return gfx_waiting(CONS32_GFX_WAIT_FRAME);
        }
        uint32_t enabled = gfx_irq_save();
        bind_display(job->index);
        gfx_irq_restore(enabled);
        job->phase = 1;
    }
    if (job->phase == 1) {
        status = gfx2_commit_start(GFX2_PART_OWNER, 0, &job->epoch);
        if (status != CONS32_DEVICE_OK) {
            return status == CONS32_DEVICE_BUSY ? gfx_waiting(CONS32_GFX_WAIT_NONE) : status;
        }
        job->phase = 2;
    }
    status = await(job->epoch, CONS32_GFX_FRAME_PUBLISHED);
    if (status == CONS32_DEVICE_OK) {
        /* The GraphicsRestores and PagesGive kernel calls return with interrupts on. */
        if (!GFX_CAN_SLEEP()) {
            return gfx_waiting(CONS32_GFX_WAIT_NONE);
        }
        session_opened();
    }
    return status;
}

static void release(void)
{
    uint32_t enabled = gfx_irq_save();

    if (GraphicsOwned()) {
        *CONS32_GRAPHICS_RELEASE = 1;
        gfx_controls_restore();
    }
    gfx_irq_restore(enabled);
    gfx_state.driver = 0;
    gfx_state.detached = false;
}

Cons32DeviceStatus gfx2_close(void)
{
    gfx_job_begin(GFX_CLOSE);
    if (!gfx2_epoch_current()) {
        gfx_state.job.phase = 4;
    }
    return gfx_waiting(CONS32_GFX_WAIT_NONE);
}

/* Phase 0 flushes what the batch holds, and phase 1 waits for the last frame's publication, so
 * the release finds the device idle. Map entries that still wait in scene staging are then
 * placed by a frame of their own, in phases 2 and 3, since the map store keeps its contents
 * between sessions as V1's maps do. A lost display or a refused list still closes. */
static Cons32DeviceStatus close_step(GfxJob *job)
{
    Cons32DeviceStatus status;

    if (job->phase == 0) {
        status = gfx2_flush_step(0, &job->index);
        if (status == CONS32_DEVICE_BUSY) {
            return waiting();
        }
        job->phase = status == CONS32_DEVICE_OK ? 1u : 4u;
        job->admitted = true;
    }
    while (job->phase < 4u) {
        if ((job->phase & 1u) != 0) {
            status = await(job->index, CONS32_GFX_FRAME_PUBLISHED);
            if (status == CONS32_DEVICE_PENDING) {
                return status;
            }
            job->phase = status == CONS32_DEVICE_OK ? job->phase + 1u : 4u;
        } else {
            gfx2_reclaim_scene();
            status = SceneLessee() == 0 && gfx2_stores_staged() != 0
                         ? gfx2_scene_place_step(&job->index)
                         : CONS32_DEVICE_INVALID;
            if (status == CONS32_DEVICE_BUSY) {
                return waiting();
            }
            job->phase = status == CONS32_DEVICE_OK ? 3u : 4u;
        }
    }

    if (!GFX_CAN_SLEEP()) {
        return gfx_waiting(CONS32_GFX_WAIT_NONE);
    }
    release();
    gfx2_hold_close();
    gfx2_queue_reset();
    gfx2_scene_reset();
    memset(gfx_state.bitmaps, 0, sizeof(gfx_state.bitmaps));
    gfx_atlas_reset();
    gfx_state.opened = false;
    gfx_state.owner = 0;
    return CONS32_DEVICE_OK;
}

/* Phase 0 flushes with the flip and phase 1 waits for the publication. A buffered session's
 * fence is its count of raster publications from 1, which the flush has counted. A direct
 * session's is the FRAME count then, and at least one vertical blank after the call, as under
 * V1. */
static Cons32DeviceStatus present_step(GfxJob *job)
{
    Cons32DeviceStatus status;

    if (job->phase == 0) {
        status = gfx2_flush_step(CONS32_GFX_FLIP, &job->index);
        if (status != CONS32_DEVICE_OK) {
            return status == CONS32_DEVICE_BUSY ? waiting() : status;
        }
        job->phase = 1;
        job->admitted = true;
        job->result = gfx_state.presents;
    }
    status = await(job->index, CONS32_GFX_FRAME_PUBLISHED);
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    return direct() ? gfx_frame_step(job) : CONS32_DEVICE_OK;
}

/* A direct session flushes first, in phase 0. The commit's PENDING span must run before its
 * frame can start, so the wait for the next FRAME count sees it through. A queue that the driver
 * owes a commit gets it here, since a program that waits for frames may call nothing else. */
static Cons32DeviceStatus frame_step(GfxJob *job)
{
    Cons32DeviceStatus status;

    if (job->phase == 0) {
        status = gfx2_flush_step(0, &job->index);
        if (status != CONS32_DEVICE_OK) {
            return status == CONS32_DEVICE_BUSY ? waiting() : status;
        }
        job->phase = 1;
    }
    gfx2_queue_pump();
    status = gfx2_commit_settle();
    if (status == CONS32_DEVICE_PENDING) {
        return gfx_waiting(CONS32_GFX_WAIT_NONE);
    }
    return status == CONS32_DEVICE_OK ? gfx_frame_step(job) : status;
}

/* Begins an operation with its first step. One that ends at once leaves no operation behind. */
static Cons32DeviceStatus begin(uint32_t kind, uint32_t phase)
{
    gfx_job_begin(kind);
    gfx_state.job.epoch = *CONS32_VIDEO_FRAME;
    gfx_state.job.phase = phase;

    Cons32DeviceStatus status = gfx2_session_step();
    if (status != CONS32_DEVICE_PENDING) {
        gfx_state.job.kind = GFX_NONE;
    }
    return status;
}

Cons32DeviceStatus gfx2_present_begin(void)
{
    return begin(GFX_PRESENT, 0);
}

Cons32DeviceStatus gfx2_frame_begin(void)
{
    return begin(GFX_FRAME, direct() ? 0u : 1u);
}

Cons32DeviceStatus gfx2_present(uint32_t *fence)
{
    Cons32DeviceStatus status = gfx2_present_begin();

    return status == CONS32_DEVICE_PENDING ? gfx_run(NULL, fence) : status;
}

/* A failed open gives the display back as the V1 open does. */
Cons32DeviceStatus gfx2_session_step(void)
{
    GfxJob *job = &gfx_state.job;
    Cons32DeviceStatus status;

    switch (job->kind) {
    case GFX_OPEN:
        status = open_step(job);
        if (status < 0) {
            release();
            gfx_state.owner = 0;
        }
        return status;
    case GFX_CLOSE:
        return close_step(job);
    case GFX_PRESENT:
        return present_step(job);
    default:
        return frame_step(job);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
