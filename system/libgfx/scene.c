/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"
#include "../include/address_limit.h"

static uint32_t active_fence;
static bool fence_live;

bool gfx_signed_half(int32_t value)
{
    return value >= -32768 && value <= 32767;
}

/* Scene mutations require an idle renderer and the scene engine (gfx_scene_owned), and in a
 * hardware session a stable raster route. A scene session has no route and no Blitter of its
 * own to wait for. */
AevumDeviceStatus gfx_scene_guard(void)
{
    if (!gfx_state.scene && !gfx_state.detached && program_limit() == 0xF0000000u) {
        int32_t route = DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_ROUTE, gfx_state.flips,
                                      gfx_state.raster | (gfx_state.mode << 8),
                                      gfx_state.route | (gfx_state.front ? 256u : 0u) | 16u);
        if (route < 0) {
            return AEVUM_GFX_REFUSED;
        }
        if (route == 2) {
            return AEVUM_DEVICE_BUSY;
        }
        return route == 1 ? AEVUM_DEVICE_OK : AEVUM_DEVICE_CONFLICT;
    }
    AevumDeviceStatus status = gfx_scene_owned();
    if (status == AEVUM_DEVICE_OK && !gfx_state.scene) {
        status = gfx_guard(false);
    }
    if (GFX_V2()) {
        return status; /* no V1 renderer to be busy */
    }
    if (status == AEVUM_DEVICE_PENDING ||
        (status == AEVUM_DEVICE_OK && (*AEVUM_VIDEO_STATUS & 3u) != GFX_RENDER_IDLE)) {
        return AEVUM_DEVICE_BUSY;
    }
    return status;
}

void gfx_scene_reset(void)
{
    fence_live = false;
}

/* Writes SUBMIT, with the renderer idle, and returns BUSY whenever the hardware refused it. A
 * refused write changes nothing, so the renderer is still idle and nothing was published; an
 * accepted SUBMIT leaves the renderer busy or ready, or, after a vertical blank, published. */
static AevumDeviceStatus submit_accepted(void)
{
    uint32_t published = *AEVUM_VIDEO_PUBLISHED;

    *AEVUM_VIDEO_SUBMIT = 1;
    if ((*AEVUM_VIDEO_STATUS & 3u) == GFX_RENDER_IDLE && *AEVUM_VIDEO_PUBLISHED == published) {
        return AEVUM_DEVICE_BUSY;
    }
    active_fence = published + 1u;
    return AEVUM_DEVICE_OK;
}

AevumDeviceStatus gfx_scene_submit(uint32_t *fence)
{
    if (!gfx_word_pointer(fence)) {
        return AEVUM_DEVICE_INVALID;
    }
    AevumDeviceStatus status = gfx_scene_idle();
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    if (GFX_V2()) {
        return gfx2_scene_submit(fence);
    }
    /* A renderer must not latch assets from a tile copy that can still fail partway. */
    if (GFX_PREPARED_TILES_BUSY) {
        return AEVUM_DEVICE_BUSY;
    }
    uint32_t enabled = gfx_irq_save();
    status = gfx_scene_guard();
    if (status == AEVUM_DEVICE_OK && gfx_blitter_busy()) {
        status = AEVUM_DEVICE_BUSY;
    }
    if (status == AEVUM_DEVICE_OK) {
        status = submit_accepted();
    }
    if (status == AEVUM_DEVICE_OK) {
        fence_live = true;
        *fence = active_fence;
    }
    gfx_irq_restore(enabled);
    return status;
}

/* The scene engine is still the session's, and a hardware session's route is unchanged. */
static AevumDeviceStatus scene_current(void)
{
    AevumDeviceStatus status = gfx_scene_owned();
    if (status == AEVUM_DEVICE_OK && !gfx_state.scene && !GFX_CURRENT()) {
        return AEVUM_DEVICE_CONFLICT;
    }
    return status;
}

AevumDeviceStatus gfx_scene_poll(uint32_t fence)
{
    AevumDeviceStatus status = gfx_scene_idle();
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    if (GFX_V2()) {
        return gfx2_scene_poll(fence);
    }
    if (!fence_live || fence != active_fence) {
        return AEVUM_DEVICE_CONFLICT;
    }
    uint32_t enabled = gfx_irq_save();
    uint32_t state = *AEVUM_VIDEO_STATUS & 3u;
    uint32_t published = *AEVUM_VIDEO_PUBLISHED;
    AevumDeviceStatus current = scene_current();
    if (current != AEVUM_DEVICE_OK) {
        status = current;
    } else if (published == fence) {
        status = AEVUM_DEVICE_OK;
    } else if (published + 1u == fence && state != GFX_RENDER_IDLE) {
        status = AEVUM_DEVICE_PENDING;
    } else {
        status = AEVUM_DEVICE_CONFLICT;
    }
    gfx_irq_restore(enabled);
    return status;
}

AevumDeviceStatus gfx_scene_wait(uint32_t fence)
{
    AevumDeviceStatus status;
    do {
        status = gfx_scene_poll(fence);
        if (status == AEVUM_DEVICE_PENDING && __builtin_rdctx(7) != 0) {
            /* A scene can only publish at vertical blank. Recheck ownership
             * and the live fence after each wake, just as in the polling path. */
            gfx_wait(AEVUM_GFX_WAIT_FRAME);
        }
    } while (status == AEVUM_DEVICE_PENDING);
    return status;
}

AevumDeviceStatus gfx_scene_size(uint32_t width, uint32_t height, uint32_t backdrop)
{
    if (width == 0 || width > 640u || height == 0 || height > 480u || backdrop > 255u) {
        return AEVUM_DEVICE_INVALID;
    }
    AevumDeviceStatus status = gfx_scene_idle();
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    if (GFX_V2()) {
        return gfx2_scene_size(width, height, backdrop);
    }
    uint32_t enabled = gfx_irq_save();
    status = gfx_scene_guard();
    if (status == AEVUM_DEVICE_OK) {
        *AEVUM_VIDEO_SCENE_SIZE = AEVUM_PACK_XY(width, height);
        *AEVUM_VIDEO_BACKDROP = backdrop;
    }
    gfx_irq_restore(enabled);
    return status;
}

/* The presentation registers stay the graphics owner's while a lease is held, so the owner
 * places the lessee's scene without waiting for its renders; a scene session is refused by
 * gfx_hardware_idle. */
static AevumDeviceStatus compose_guard(void)
{
    if (SceneLessee() == 0) {
        return gfx_scene_guard();
    }
    AevumDeviceStatus status = gfx_guard(false);
    return status == AEVUM_DEVICE_PENDING ? AEVUM_DEVICE_BUSY : status;
}

AevumDeviceStatus gfx_scene_compose(const AevumGfxComposition *composition)
{
    if (!gfx_word_buffer(composition, sizeof(*composition))) {
        return AEVUM_DEVICE_INVALID;
    }
    AevumGfxComposition value = *composition;
    if (value.control > 3u || value.key > 255u || !gfx_signed_half(value.x) ||
        !gfx_signed_half(value.y) || !gfx_signed_half(value.clip.x) ||
        !gfx_signed_half(value.clip.y) || value.clip.width > 65535u || value.clip.height > 65535u) {
        return AEVUM_DEVICE_INVALID;
    }
    AevumDeviceStatus status = gfx_hardware_idle();
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    if (GFX_PREPARED_BANK_BUSY) {
        return AEVUM_DEVICE_BUSY;
    }
    uint32_t enabled = gfx_irq_save();
    status = compose_guard();
    if (status == AEVUM_DEVICE_OK) {
        *AEVUM_PRESENT_ORIGIN = AEVUM_PACK_XY(value.x, value.y);
        *AEVUM_PRESENT_CLIP_ORIGIN = AEVUM_PACK_XY(value.clip.x, value.clip.y);
        *AEVUM_PRESENT_CLIP_SIZE = AEVUM_PACK_XY(value.clip.width, value.clip.height);
        *AEVUM_PRESENT_KEY = value.key;
        *AEVUM_PRESENT_CONTROL = value.control;
    }
    gfx_irq_restore(enabled);
    return status;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
