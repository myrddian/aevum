/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"
#include "../include/address_limit.h"

uint32_t gfx_irq_save(void)
{
    /* Protected DI and EI are no-ops. Keep ownership checks in both
     * the library and the driver without three privileged exits. */
    if (program_limit() == 0xF0000000u) {
        return 2; /* Sleep is allowed. Only a saved supervisor IE of 1 needs EI. */
    }
    uint32_t enabled = __builtin_rdctx(7);
    __builtin_di();
    return enabled;
}

void gfx_irq_restore(uint32_t enabled)
{
    if (enabled == 1u) {
        __builtin_ei();
    }
}

uint32_t gfx_flip_count(void)
{
    return gfx_state.raster ? *AEVUM_RASTER_FLIPS_1024 : *AEVUM_RASTER_FLIPS_640;
}

uint32_t gfx_front(uint32_t status)
{
    return (status >> (4u + gfx_state.raster)) & 1u;
}

bool gfx_routing(uint32_t status)
{
    return *AEVUM_VIDEO_RASTER == gfx_state.raster && *AEVUM_MODE == gfx_state.mode &&
           *AEVUM_RASTER_BUFFER_CONTROL == gfx_state.route && (status & 3u) == gfx_state.route;
}

/* Only the V1 driver asks: a V2 machine has no Blitter state, and its transfers run inside
 * frames. */
bool gfx_blitter_busy(void)
{
    return (*AEVUM_BLIT_STATUS & AEVUM_BLIT_BUSY) != 0;
}

/* The V1 driver's route. The caller holds IE off through the batch. A latched routing change is
 * possible only if the requested and active modes differ. An outstanding flip can still retire.
 * A session that is not the V1 driver's asks GFX_CURRENT instead, which never comes here. */
bool gfx_epoch_current(void)
{
    uint32_t raster = gfx_state.raster;
    uint32_t route = gfx_state.route;
    const volatile uint32_t *flips = raster ? AEVUM_RASTER_FLIPS_1024 : AEVUM_RASTER_FLIPS_640;
    uint32_t expected = gfx_state.flips;
    if (program_limit() == 0xF0000000u) {
        return DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_ROUTE, expected, raster | (gfx_state.mode << 8),
                             route | (gfx_state.front ? 256u : 0u)) == 1;
    }
    if (*flips != expected) {
        return false;
    }
    uint32_t front_bit = 1u << (4u + raster);
    uint32_t mask = 3u | front_bit | AEVUM_BUFFER_PENDING(route);
    uint32_t routing = route | (gfx_state.front ? front_bit : 0u);
    return GFX_ROUTE_CURRENT(flips, expected, mask, routing, raster, gfx_state.mode, route);
}

/* A pane session draws in RAM without the Blitter, so it never waits for it, and the V2 driver's
 * transfers wait inside frames (detached.c). */
AevumDeviceStatus gfx_guard(bool blit)
{
    if (gfx_state.detached) {
        return gfx_detached_guard();
    }
    int32_t route;
    if (program_limit() == 0xF0000000u) {
        route = DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_ROUTE, gfx_state.flips,
                              gfx_state.raster | (gfx_state.mode << 8),
                              gfx_state.route | (gfx_state.front ? 256u : 0u) | 32u);
    } else {
        if (!gfx_epoch_current()) {
            return AEVUM_DEVICE_CONFLICT;
        }
        route = (*AEVUM_BLIT_STATUS & AEVUM_BLIT_BUSY) ? 2 : 1;
    }
    if (route < 1) {
        return AEVUM_DEVICE_CONFLICT;
    }
    if (route == 2) {
        gfx_state.job.wait = AEVUM_GFX_WAIT_BLIT;
        return AEVUM_DEVICE_PENDING;
    }
    if (blit && (*AEVUM_VIDEO_STATUS & 3u) == 1u) {
        gfx_state.job.wait = AEVUM_GFX_WAIT_RENDER;
        return AEVUM_DEVICE_PENDING;
    }
    return AEVUM_DEVICE_OK;
}

GfxOperand gfx_operand(const GfxSurface *surface, int32_t x, int32_t y)
{
    GfxOperand operand = {surface->base, 0, 0};
    if (surface->raster) {
        operand.xy = AEVUM_PACK_XY(x, y);
    } else {
        operand.base += (uint32_t)y * surface->stride + (uint32_t)x;
        operand.stride = surface->stride;
    }
    return operand;
}

AevumDeviceStatus gfx_start_command(const GfxCommand *command)
{
    AevumDeviceStatus status = gfx_guard(true);
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }

    if (command->operation != AEVUM_BLIT_FILL && command->operation != AEVUM_BLIT_LINE) {
        *AEVUM_BLIT_SRC = command->source.base;
        *AEVUM_BLIT_SRC_XY = command->source.xy;
        *AEVUM_BLIT_SRC_STRIDE = command->source.stride;
    }
    *AEVUM_BLIT_DST = command->destination.base;
    *AEVUM_BLIT_DST_XY = command->destination.xy;
    *AEVUM_BLIT_DST_STRIDE = command->destination.stride;
    *AEVUM_BLIT_SIZE = command->size;
    *AEVUM_BLIT_COLOR = command->color;
    *AEVUM_BLIT_MODE = command->mode;
    *AEVUM_BLIT_END_XY = command->end;
    *AEVUM_BLIT_START = command->operation;
    if (AEVUM_BLIT_RESULT(*AEVUM_BLIT_STATUS) != 0) {
        return AEVUM_DEVICE_CONFLICT;
    }
    return AEVUM_DEVICE_OK;
}

/* Copy, fill and key copy in the session's logic mode. */
AevumDeviceStatus gfx_start_blit(uint32_t operation, const GfxOperand *source,
                                  const GfxOperand *destination, uint32_t size, uint32_t color)
{
    GfxCommand command = {{0, 0, 0}, *destination, size, color, gfx_state.logic, 0, operation};
    if (source) {
        command.source = *source;
    }
    return gfx_start_command(&command);
}

AevumDeviceStatus gfx_issue_blit(uint32_t operation, const GfxOperand *source,
                                  const GfxOperand *destination, uint32_t size, uint32_t color)
{
    AevumDeviceStatus status = gfx_start_blit(operation, source, destination, size, color);
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    gfx_state.job.admitted = true;
    gfx_state.job.wait = AEVUM_GFX_WAIT_BLIT;
    return AEVUM_DEVICE_PENDING;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
