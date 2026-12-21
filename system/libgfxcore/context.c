/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "../include/address_limit.h"
#include "storage.h"

#include <cons32.h>
#include <cons32_compact.h>
#include <cons32_g2_driver.h>
#include <kernel.h>
#include <string.h>

GcState gc_state;
static GcCleanup cleanup[8];
static uint32_t cleanups;

bool gc_on_close(GcCleanup fn)
{
    for (uint32_t i = 0; i < cleanups; i++) {
        if (cleanup[i] == fn) {
            return true;
        }
    }
    if (!fn || cleanups == 8u) {
        return false;
    }
    cleanup[cleanups++] = fn;
    return true;
}

/* Transient handles occupy a separate range from resource, view and fence tokens. */
static uint32_t generation;

uint32_t gc_gen(void)
{
    if (generation == 0x3fffffffu) {
        return 0;
    }
    generation++;
    return 0x40000000u | generation;
}

bool gc_bytes(const void *ptr, uint32_t bytes)
{
    if (bytes == 0) {
        return true;
    }
#ifdef __CONS32__
    uint32_t address = (uint32_t)ptr;
    uint32_t limit = program_limit();
    return address != 0 && address < limit && bytes <= limit - address;
#else
    return ptr != NULL;
#endif
}

bool gc_buffer(const void *ptr, uint32_t bytes)
{
    return ((unsigned long)ptr & 3u) == 0 && gc_bytes(ptr, bytes);
}

CoreContext gc_context_id(void)
{
    return gc_state.id;
}

uint32_t gc_frame_id(void)
{
    return gc_state.token;
}

uint32_t gc_epoch(void)
{
    return gc_state.epoch;
}

uint32_t gc_output(void)
{
    return gc_state.caps.tram_output;
}

bool gc_context(CoreContext ctx)
{
    return ctx != 0 && ctx == gc_state.id && gc_state.owner == program_task_id();
}

bool gc_frame(CoreFrame *frame)
{
    return !gc_state.job && gc_state.token != 0 && gc_buffer(frame, sizeof(*frame)) &&
           frame->token == gc_state.token && gc_context(gc_state.id);
}

bool gc_shortage(uint32_t budget, uint32_t required, uint32_t available)
{
    gc_state.status.budget = budget;
    gc_state.status.required = required;
    gc_state.status.available = available;
    return false;
}

/* The context and CPU programs survive a handover. Asset handles still describe the
 * extents that the caller must repopulate. All views and decoded bindings expire. */
Cons32DeviceStatus gc_result(Cons32DeviceStatus status)
{
    if (status == CONS32_DEVICE_LOST && !gc_state.lost) {
        gc_state.lost = true;
        gc_state.epoch++;
        gc_retire(0);
        gc_expire_fences();
        gc_expire();
        gc_pp_reset(true);
        gc_backend_reset();
    }
    return status;
}

static Cons32DeviceStatus acquire(void)
{
    Cons32G2Caps hw;
    Cons32DeviceStatus status = g2_caps(&hw);
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    /* Cache once per acquisition so recording a transfer never touches the device. */
    gc_state.compact = (*CONS32_IRQ_ENABLE & (1u << 8)) != 0 &&
                       CONS32_COMPACT_PROFILE(*CONS32_SYSTEM_FEATURES);
    gc_state.caps.tram_input = hw.tram_input;
    gc_state.caps.tram_map = hw.tram_map;
    gc_state.caps.tram_output = hw.tram_output;
    gc_state.caps.vram = hw.vram;
    gc_state.caps.epoch = hw.epoch;
    gc_backend_reset();
    return g2_raw_begin();
}

Cons32DeviceStatus core_open(uint32_t mode, uint32_t flags, CoreContext *out)
{
    if (!gc_buffer(out, sizeof(*out)) || mode > CORE_640 || flags > CORE_HIDDEN ||
        (mode == CORE_1024 && flags != 0)) {
        return CONS32_DEVICE_INVALID;
    }
    if (gc_state.id) {
        return CONS32_DEVICE_BUSY;
    }
    CoreContext id = gc_gen();
    if (!id) {
        return CONS32_DEVICE_NO_SPACE;
    }
    Cons32DeviceStatus status = g2_driver_open(mode, flags);
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    status = acquire();
    if (status != CONS32_DEVICE_OK) {
        g2_close();
        return status;
    }
    gc_state.id = id;
    memset(&gc_state.status, 0, sizeof(gc_state.status));
    gc_state.owner = TaskId();
    gc_state.lost = false;
    gc_state.epoch++;
    gc_state.caps.width = mode == CORE_640 ? 640u : 1024u;
    gc_state.caps.height = mode == CORE_640 ? 480u : 768u;
    *out = gc_state.id;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus core_close(CoreContext ctx)
{
    if (!gc_context(ctx)) {
        return CONS32_DEVICE_INVALID;
    }
    Cons32DeviceStatus status = g2_close();
    if (status == CONS32_DEVICE_OK) {
        gc_retire(0);
        while (cleanups) {
            cleanup[--cleanups]();
        }
        gc_clear_lists();
        gc_pp_reset(false);
        gc_expire_fences();
        gc_state.lost = false;
        gc_expire();
        gc_state.id = 0;
    }
    return status;
}

Cons32DeviceStatus core_restore(CoreContext ctx)
{
    if (!gc_context(ctx)) {
        return CONS32_DEVICE_INVALID;
    }
    if (!gc_state.lost) {
        Cons32G2Frame frame;
        Cons32DeviceStatus status = gc_result(g2_frame_status(&frame));
        if (status != CONS32_DEVICE_LOST) {
            return status;
        }
    }
    Cons32DeviceStatus status = g2_restore();
    if (status == CONS32_DEVICE_OK) {
        status = acquire();
        gc_state.lost = status != CONS32_DEVICE_OK;
    }
    return status;
}

Cons32DeviceStatus core_caps(CoreContext ctx, CoreCaps *out)
{
    if (!gc_context(ctx) || !gc_buffer(out, sizeof(*out))) {
        return CONS32_DEVICE_INVALID;
    }
    *out = gc_state.caps;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus core_status(CoreContext ctx, CoreStatus *out)
{
    if (!gc_context(ctx) || !gc_buffer(out, sizeof(*out))) {
        return CONS32_DEVICE_INVALID;
    }
    *out = gc_state.status;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus core_palette(CoreContext ctx, uint32_t which, uint32_t first,
                                const uint32_t *rgb, uint32_t count)
{
    if (!gc_context(ctx)) {
        return CONS32_DEVICE_INVALID;
    }
    if (gc_state.lost) {
        return CONS32_DEVICE_LOST;
    }
    return gc_result(g2_palette_set(which, first, rgb, count));
}

Cons32DeviceStatus core_copper_commit(CoreContext ctx, const uint32_t *moves, uint32_t count)
{
    if (!gc_context(ctx)) {
        return CONS32_DEVICE_INVALID;
    }
    return gc_state.lost ? CONS32_DEVICE_LOST : gc_result(g2_copper_commit(moves, count));
}

Cons32DeviceStatus core_copper_disable(CoreContext ctx)
{
    if (!gc_context(ctx)) {
        return CONS32_DEVICE_INVALID;
    }
    return gc_state.lost ? CONS32_DEVICE_LOST : gc_result(g2_copper_disable());
}

Cons32DeviceStatus gc_font_read(uint8_t *bytes)
{
    if (gc_state.lost) {
        return CONS32_DEVICE_LOST;
    }
    return gc_result(g2_font_read(0, bytes, 256));
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
