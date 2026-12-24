/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"
#include "atlas.h"
#include <aevum_g2_driver.h>

/* Sessions (spec/abi/libg2-v1.md#sessions). One direct session per claim. Closing
 * leaves the claim with the task until it ends or explicitly returns a loan.
 * Every device write is in a guarded span. */

G2State g2_state;

static void display_save(void)
{
    g2_state.saved[0] = *AEVUM_MODE;
    g2_state.saved[1] = *AEVUM_VIDEO_RASTER;
}

/* GRAPHICS_RELEASE stops the device and discards a commit that has not started, and the display
 * controls are put back. The caller holds a guarded span. */
static void display_release(void)
{
    *AEVUM_GRAPHICS_RELEASE = 1;
    *AEVUM_VIDEO_RASTER = g2_state.saved[1];
    *AEVUM_MODE = g2_state.saved[0];
}

/* The session ends, and the claim stays the task's. A session that is lent away writes nothing:
 * its claim ends with the task, as LIBGFX v1's does. */
static void session_end(void)
{
    uint32_t enabled;
    AevumDeviceStatus status;

    enabled = g2_guard_owned(&status);
    if (status == AEVUM_DEVICE_OK) {
        display_release();
    }
    g2_guard_end(enabled);
    (void)g2_state.graphics_restores(0); /* the claim stays the task's, the declaration not */
    gfx2_state.settling = false;
    g2_state.open = false;
    g2_state.opening = false;
    g2_state.raw = false;
    g2_state.free_running = false;
    g2_atlas_reset(); /* the program's heap given back; the asset heap ends with the session */
}

/* Steps 3 and 4 of the open: release and wait for the frame state IDLE, then RASTER, MODE and
 * the working set of the bind frame, which is committed with ONCE and published. Each span tests
 * against the epoch read right after the claim. */
static AevumDeviceStatus bind(void)
{
    AevumDeviceStatus status;
    uint32_t stamp;
    uint32_t enabled = g2_guard_begin(&status);

    if (status == AEVUM_DEVICE_OK) {
        display_save();
        *AEVUM_GRAPHICS_RELEASE = 1;
    }
    g2_guard_end(enabled);
    if (status == AEVUM_DEVICE_OK) {
        status = gfx2_idle();
    }
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    enabled = g2_guard_begin(&status);
    if (status == AEVUM_DEVICE_OK) {
        *AEVUM_VIDEO_RASTER = g2_state.raster;
        *AEVUM_MODE = g2_state.display_mode;
        g2_bind_frame();
    }
    g2_guard_end(enabled);
    if (status == AEVUM_DEVICE_OK) {
        status = g2_commit(GFX2_PART_OWNER, 0, &stamp);
    }
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    g2_state.opening = false;
    return g2_wait_published(stamp);
}

/* The session's state from the claim on. The kernel's exports are looked up here, with
 * interrupts on, so the spans only call through the pointers. */
static void session_begin(uint32_t mode, uint32_t flags)
{
    g2_state.open = true;
    g2_state.opening = true;
    g2_state.raw = false;
    g2_state.free_running = false;
    g2_state.owner = TaskId();
    g2_state.mode = mode;
    g2_state.truecolour = (flags & AEVUM_G2_TRUECOLOUR) != 0;
    g2_state.raster = (mode == AEVUM_G2_1024 ? 1u : 0u) | (g2_state.truecolour ? 2u : 0u);
    g2_state.display_mode = (flags & AEVUM_G2_HIDDEN) ? 1u : 0u;
    g2_state.epoch = g2_epoch_now();
    g2_assets_reset();
    g2_atlas_reset();
    g2_font_reset();
    g2_tc_reset();
}

/* Kernel ABI v9's four exports, required since plan Task 14 (ruling N6 ended). */
static bool exports_found(void)
{
    g2_state.graphics_epoch = (G2EpochFn)SymLookup("GraphicsEpoch");
    g2_state.graphics_owned = (G2OwnedFn)SymLookup("GraphicsOwned");
    g2_state.sleep_edges = (G2SleepFn)SymLookup("SleepEdges");
    g2_state.graphics_wait = (G2WaitFn)SymLookup("GraphicsWait");
    g2_state.graphics_restores = (G2RestoresFn)SymLookup("GraphicsRestores");
    return g2_state.graphics_epoch != NULL && g2_state.graphics_owned != NULL &&
           g2_state.graphics_wait != NULL && g2_state.graphics_restores != NULL;
}

/* Check the target before taking the claim or touching display controls. The display flags
 * select MODE in the 640 mode only, as LIBGFX v1's do. */
static AevumDeviceStatus open_session(uint32_t mode, uint32_t flags, bool managed)
{
    static bool managed_claim;
    if (!gfx2_target_allowed() || (*AEVUM_SYSTEM_FEATURES & G2_SYSTEM_V2) == 0) {
        return AEVUM_DEVICE_FAULT_UNAVAILABLE;
    }
    uint32_t display = flags & ~AEVUM_G2_TRUECOLOUR;
    if (mode > AEVUM_G2_640 || (display & ~AEVUM_G2_HIDDEN) != 0 ||
        (display != 0 && mode == AEVUM_G2_1024)) {
        return AEVUM_DEVICE_INVALID;
    }
    if (__builtin_rdctx(7) == 0 || g2_state.open) {
        return AEVUM_DEVICE_BUSY;
    }
    if (!exports_found()) {
        return AEVUM_DEVICE_FAULT_UNAVAILABLE;
    }
    /* A retained claim admits only the same managed owner and mode. A
     * returned loan still goes through normal acquisition (ADR 0049). */
    if (g2_state.graphics_owned() == 1 &&
        (!managed || !managed_claim || g2_state.owner != TaskId() ||
         g2_state.mode != mode || g2_state.epoch != g2_epoch_now())) {
        return AEVUM_DEVICE_BUSY;
    }
    if ((flags & AEVUM_G2_TRUECOLOUR) && !(*AEVUM_GFX2_PP_CAPS & AEVUM_GFX2_CAP_TRUECOLOUR)) {
        return AEVUM_DEVICE_FAULT_UNAVAILABLE;
    }
    AevumDeviceStatus status = GraphicsAcquire();
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    (void)g2_state.graphics_restores(1); /* the session handles LOST: a hold keeps it (D3) */
    managed_claim = managed;
    session_begin(mode, flags);
    status = bind();
    if (status != AEVUM_DEVICE_OK) {
        session_end();
    }
    return status;
}

AevumDeviceStatus g2_open(uint32_t mode, uint32_t flags)
{
    return open_session(mode, flags, false);
}

AevumDeviceStatus g2_driver_open(uint32_t mode, uint32_t flags)
{
    return open_session(mode, flags, true);
}

/* A committed frame cannot be cancelled: the close waits for the last one's publication, at
 * most G2_SETTLE_FRAMES blanks, or with interrupts off returns BUSY and closes nothing. */
AevumDeviceStatus g2_close(void)
{
    if (!g2_state.open || g2_state.owner != TaskId()) {
        return AEVUM_DEVICE_INVALID;
    }
    bool sleeps = __builtin_rdctx(7) != 0;

    for (uint32_t blanks = 0; blanks < G2_SETTLE_FRAMES; blanks++) {
        if (g2_owned() != AEVUM_DEVICE_OK || gfx2_published(gfx2_state.issued) ||
            (gfx2_list_error(*AEVUM_GFX2_STATUS, gfx2_state.issued) &&
             AEVUM_GFX2_FRAME_STATE(*AEVUM_GFX2_STATUS) == AEVUM_GFX2_FRAME_IDLE)) {
            break;
        }
        if (!sleeps) {
            return AEVUM_DEVICE_BUSY;
        }
        gfx_wait(AEVUM_GFX_WAIT_FRAME);
    }
    session_end();
    return AEVUM_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
