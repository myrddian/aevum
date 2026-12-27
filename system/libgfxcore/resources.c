/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "storage.h"

/* Input and map RAM are disjoint first-fit pools. G2 owns the VRAM allocator so its
 * normal page locks and asset lifetime checks still cover every managed allocation. */
static GcAllocation allocations[GC_RESOURCES];
static uint32_t generation;

GcAllocation *gc_allocation(CoreResource id)
{
    GcAllocation *a = &allocations[id & (GC_RESOURCES - 1u)];
    return id && a->id == id ? a : NULL;
}

void gc_expire(void)
{
    gc_drop_views(0);
    for (uint32_t i = 0; i < GC_RESOURCES; i++) {
        allocations[i].last = 0;
        if (!gc_state.lost) {
            allocations[i].id = 0;
        }
    }
}

static AevumDeviceStatus take_vram(GcAllocation *a, uint32_t flags)
{
    AevumG2Asset info;
    uint32_t page = flags & CORE_PAGE ? AEVUM_G2_ASSET_PAGE : 0;
    AevumDeviceStatus status = g2_asset_alloc(a->bytes, page, &a->asset);
    if (status == AEVUM_DEVICE_OK) {
        status = g2_asset_info(a->asset, &info);
        if (status == AEVUM_DEVICE_OK) {
            a->base = info.vram;
        } else {
            g2_asset_free(a->asset);
        }
    }
    return status;
}

static AevumDeviceStatus take_tram(GcAllocation *a)
{
    uint32_t end = a->space == CORE_INPUT ? gc_state.caps.tram_input : gc_state.caps.tram_map;
    uint32_t start = 0;
    uint32_t largest = 0;
    for (;;) {
        uint32_t next = end;
        uint32_t after = end;
        for (uint32_t i = 0; i < GC_RESOURCES; i++) {
            GcAllocation *b = &allocations[i];
            if (b->id && b->space == a->space && b->base >= start && b->base < next) {
                next = b->base;
                after = (b->base + b->bytes + 3u) & ~3u;
            }
        }
        if (a->bytes <= next - start) {
            a->base = start;
            return AEVUM_DEVICE_OK;
        }
        if (next - start > largest) {
            largest = next - start;
        }
        if (after >= end) {
            gc_shortage(CORE_POOL, a->bytes, largest);
            return AEVUM_DEVICE_NO_SPACE;
        }
        start = after;
    }
}

AevumDeviceStatus core_alloc(CoreContext ctx, uint32_t space, uint32_t bytes, uint32_t flags,
                              CoreResource *out)
{
    if (!gc_context(ctx) || !gc_buffer(out, sizeof(*out)) || !bytes || space > CORE_MAP ||
        (flags && (space != CORE_VRAM || flags != CORE_PAGE))) {
        return AEVUM_DEVICE_INVALID;
    }
    if (gc_state.lost) {
        return AEVUM_DEVICE_LOST;
    }
    uint32_t i = 0;
    while (i < GC_RESOURCES && allocations[i].id) {
        i++;
    }
    if (i == GC_RESOURCES || generation == 0x3fffffu) {
        gc_shortage(CORE_POOL, 1, 0);
        return AEVUM_DEVICE_NO_SPACE;
    }
    GcAllocation *a = &allocations[i];
    a->space = space;
    a->bytes = bytes;
    a->last = 0;
    a->asset = 0;
    AevumDeviceStatus status = space == CORE_VRAM ? take_vram(a, flags) : take_tram(a);
    if (status != AEVUM_DEVICE_OK) {
        if (space == CORE_VRAM && status == AEVUM_DEVICE_NO_SPACE) {
            AevumG2Caps hw;
            if (g2_caps(&hw) == AEVUM_DEVICE_OK) {
                gc_shortage(CORE_POOL, bytes, hw.asset_free);
            }
        }
        return gc_result(status);
    }
    generation++;
    a->id = 0x10000000u | generation * GC_RESOURCES | i;
    *out = a->id;
    return AEVUM_DEVICE_OK;
}

/* Whether core_alloc would find bytes of VRAM once the freed allocations were released. They stay as
 * they are, and one that a draft or an unfinished frame uses cannot be released yet. */
AevumDeviceStatus core_fits(CoreContext ctx, uint32_t bytes, const CoreResource *freed, uint32_t count)
{
    uint32_t assets[GC_RESOURCES];
    uint32_t live = 0;

    if (!gc_context(ctx) || !bytes || count > GC_RESOURCES ||
        !gc_buffer(freed, count * sizeof(*freed))) {
        return AEVUM_DEVICE_INVALID;
    }
    if (gc_state.lost) {
        return AEVUM_DEVICE_LOST;
    }
    for (uint32_t i = 0; i < count; i++) {
        GcAllocation *a = gc_allocation(freed[i]);
        if (!a || !a->asset) {
            return AEVUM_DEVICE_INVALID;
        }
        assets[i] = a->asset;
    }
    for (uint32_t i = 0; i < GC_RESOURCES; i++) {
        live += allocations[i].id != 0;
    }
    if (live - count >= GC_RESOURCES || generation == 0x3fffffu) {
        return AEVUM_DEVICE_NO_SPACE;
    }
    return g2_asset_fits(bytes, assets, count);
}

AevumDeviceStatus gc_pin_status(CoreResource resource)
{
    GcAllocation *a = gc_allocation(resource);
    if (!a) {
        return AEVUM_DEVICE_INVALID;
    }
    if (gc_state.token) {
        for (uint32_t i = 1; i <= gc_state.draft.surfaces; i++) {
            if (gc_resource(gc_state.surface[i]) == resource) {
                return AEVUM_DEVICE_BUSY;
            }
        }
        for (uint32_t i = 0; i < gc_state.draft.uploads; i++) {
            if (gc_state.upload[i].resource == resource) {
                return AEVUM_DEVICE_BUSY;
            }
        }
        for (uint32_t i = 0; i < gc_state.draft.borrows; i++) {
            if (gc_resource(gc_state.borrowed[i]) == resource) {
                return AEVUM_DEVICE_BUSY;
            }
        }
    }
    return gc_poll(a->last);
}

AevumDeviceStatus core_release(CoreContext ctx, CoreResource res)
{
    if (!gc_context(ctx)) {
        return AEVUM_DEVICE_INVALID;
    }
    AevumDeviceStatus status = gc_pin_status(res);
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    GcAllocation *a = gc_allocation(res);
    if (a->asset) {
        status = gc_result(g2_asset_free(a->asset));
        if (status != AEVUM_DEVICE_OK) {
            return status;
        }
    }
    gc_drop_views(res);
    a->id = 0;
    return AEVUM_DEVICE_OK;
}

AevumDeviceStatus core_upload(CoreContext ctx, CoreResource res, uint32_t offset,
                               const uint8_t *bytes, uint32_t count, uint32_t *done)
{
    GcAllocation *a = gc_allocation(res);
    if (!gc_context(ctx) || !a || !a->asset || ((offset | count) & 3u) || offset > a->bytes ||
        count > a->bytes - offset || !gc_bytes(bytes, count) ||
        (done && !gc_buffer(done, sizeof(*done)))) {
        return AEVUM_DEVICE_INVALID;
    }
    if (gc_state.lost) {
        return AEVUM_DEVICE_LOST;
    }
    AevumDeviceStatus status = gc_pin_status(res);
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    if (gc_state.job) {
        return AEVUM_DEVICE_BUSY;
    }
    return gc_result(g2_asset_upload(a->asset, offset, bytes, count, done));
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
