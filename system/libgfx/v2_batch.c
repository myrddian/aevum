/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "v2_hold.h"

#include <aevum_gfx2.h>
#include <string.h>

/* The batch (spec/abi/libgfx-v3.md#the-v2-drivers-model, libgfx-v3-frames.md#building-the-owner-
 * part): the transfers recorded since the last flush, written straight into the disarmed owner
 * part. Copy programs can take several words. A flush closes the part with JUMP 512 and commits
 * it. The part is rewritten only once the frame of the earlier flush has started, so one frame
 * is in flight at a time. */

#define NO_LIMIT 0xffffffffu
/* What every frame costs before its transfers: FRAME_BASE, L_FRAME, the gates, JUMPs and END. */
#define FRAME_FIXED (64u + 4096u + 8u)

typedef struct {
    bool open; /* the earlier flush has started and the owner part is this batch's */
    Gfx2Copies copies;
    uint32_t words;
    uint32_t id; /* counts the batches from 1, so that staging and bitmaps tell them apart */
    uint32_t count; /* transfers recorded */
    uint32_t cost; /* an upper bound of the frame's edges so far */
    uint32_t surfaces; /* slots 3 to 2 + surfaces are assigned */
    Gfx2SurfaceKey keys[GFX2_OWNER_SURFACES];
    Gfx2Transfer commands[GFX2_OWNER_SLOTS + GFX2_SCENE_SLOTS];
} Batch;

static Batch batch;

void gfx2_batch_reset(void)
{
    batch.open = false;
    batch.id = 0;
    batch.surfaces = 0;
    batch.count = 0;
    gfx2_flight_reset();
}

/* The flushed batch's surfaces, for the frames in flight (v2_flight.c). */
static void flight_note(uint32_t stamp)
{
    uint32_t bases[GFX2_OWNER_SURFACES];

    for (uint32_t i = 0; i < batch.surfaces; i++) {
        bases[i] = batch.keys[i].base;
    }
    gfx2_flight_note(stamp, bases, batch.surfaces);
}

bool gfx2_batch_names(uint32_t base)
{
    for (uint32_t i = 0; batch.open && i < batch.surfaces; i++) {
        if (batch.keys[i].base == base) {
            return true;
        }
    }
    return false;
}

uint32_t gfx2_batch_id(void)
{
    return batch.open ? batch.id : 0;
}

uint32_t gfx2_batch_count(void)
{
    return batch.open ? batch.count : 0;
}

void gfx2_batch_close(void)
{
    batch.open = false;
    batch.count = 0;
}

/* The part of the raster a transfer can draw: its box, moved by its window's origin and kept
 * inside the window. False for a transfer to a bitmap. */
static bool raster_box(const Gfx2Transfer *t, GfxBox *box)
{
    int32_t x = gfx2_signed_half(t->dst_xy);
    int32_t y = gfx2_signed_half(t->dst_xy >> 16);
    GfxBox window = gfx_box(0, 0, gfx_state.width, gfx_state.height);

    if (t->destination != GFX2_SLOT_RASTER) {
        uint32_t index = t->destination - GFX2_SLOT_OWNER_SURFACES;
        const Gfx2SurfaceKey *key = &batch.keys[index];
        if (index >= batch.surfaces ||
            key->word3 != GFX2_SURFACE_WORD3(GFX2_FORMAT_8BPP, GFX2_ROLE_RASTER_BACK)) {
            return false;
        }
        window = gfx_box((int32_t)(key->base % key->stride), (int32_t)(key->base / key->stride),
                         key->size & 0xffffu, key->size >> 16);
    }
    GfxBox drawn = gfx_box(window.left + x, window.top + y, t->size & 0xffffu, t->size >> 16);
    if (t->op == GFX2_OP_LINE) {
        int32_t end_x = window.left + gfx2_signed_half(t->end_xy);
        int32_t end_y = window.top + gfx2_signed_half(t->end_xy >> 16);
        drawn.left = drawn.left < end_x ? drawn.left : end_x;
        drawn.top = drawn.top < end_y ? drawn.top : end_y;
        drawn.right = (window.left + x > end_x ? window.left + x : end_x) + 1;
        drawn.bottom = (window.top + y > end_y ? window.top + y : end_y) + 1;
    }
    *box = gfx_intersect(&drawn, &window);
    return !gfx_empty(box);
}

static void append(const Gfx2Transfer *t, uint32_t charge, bool drawing)
{
    GfxBox box;

    Gfx2Copies *copies = gfx_single_raster() ? &batch.copies : NULL;
    /* A direct page sync is dead when the first draw replaces the whole
     * raster without reading it. Retain partial and destination-dependent syncs. */
    if (copies && batch.count == 1 && batch.commands[0].source == GFX2_SLOT_RASTER_FRONT &&
        t->destination == GFX2_SLOT_RASTER && !t->mode && !t->dst_xy &&
        t->size == AEVUM_PACK_XY(gfx_state.width, gfx_state.height) &&
        (t->op == GFX2_OP_FILL || (t->op == GFX2_OP_COPY && t->source >= GFX2_SLOT_OWNER_SURFACES))) {
        batch.words = 0;
        batch.count = 0;
        batch.cost = FRAME_FIXED;
    }
    batch.commands[batch.count] = *t;
    batch.words += gfx2_write_transfer(batch.count, batch.words, t, copies, batch.keys);
    batch.count++;
    batch.cost += charge;
    if (drawing && gfx_state.route == 0 && raster_box(t, &box)) {
        gfx2_sync_drawn(&box);
    }
}

/* Put back the interrupted batch without advancing damage, staging, the queue or page sync. */
void gfx2_batch_rewrite(void)
{
    if (batch.open) {
        gfx2_write_batch(batch.keys, batch.surfaces, batch.commands, batch.count);
        batch.words = batch.count;
        batch.copies.fill = 0;
    }
}

void gfx2_append(const Gfx2Transfer *transfer, uint32_t charge)
{
    append(transfer, charge, true);
}

/* Takes the owner part for a new batch once the earlier flush has started. A direct session's
 * part begins with the replace COPY that brings the back page level with the front (ruling F6).
 * A wait that ends in CONFLICT found the earlier commit discarded and nothing more will start it:
 * by a refusal already reported, after which the session draws on, or by a release, which
 * gfx2_route_current sees once the wait is over. */
static AevumDeviceStatus take_slots(bool sleeps)
{
    if (!gfx_single_raster() && !batch.surfaces && gfx2_session_take(0)) {
        gfx2_scene_withdrawn();
        return AEVUM_DEVICE_OK;
    }
    AevumDeviceStatus status =
        gfx2_wait(gfx2_state.issued, AEVUM_GFX_FRAME_STARTED, sleeps ? NO_LIMIT : 0);
    if (status == AEVUM_DEVICE_OK) {
        status = gfx2_owner_slot(sleeps);
    }
    if (!gfx2_route_current()) {
        return AEVUM_DEVICE_CONFLICT;
    }
    if (status == AEVUM_DEVICE_PENDING) {
        return AEVUM_DEVICE_BUSY;
    }
    if (status != AEVUM_DEVICE_OK && status != AEVUM_DEVICE_CONFLICT) {
        return status;
    }

    /* The earlier batch's surfaces are withdrawn, so that the sets to come lock only the VRAM
     * their own transfers name (spec/devices/mmio-v14-upload.md#vram-pages-and-reference-masks). */
    for (uint32_t i = 0; i < batch.surfaces; i++) {
        AEVUM_GFX2_SLOT(GFX2_SLOT_OWNER_SURFACES + i)[3] = 0;
    }
    gfx2_reclaim_scene();
    if (gfx_single_raster()) {
        for (uint32_t i = 0; i < batch.copies.used; i++) {
            AEVUM_GFX2_SLOT(GFX2_SLOT_SCENE_SURFACES + i)[3] = 0;
        }
    } else {
        gfx2_scene_withdraw();
    }
    return AEVUM_DEVICE_OK;
}

static AevumDeviceStatus batch_take(bool sleeps)
{
    GfxBox box;
    AevumDeviceStatus status = take_slots(sleeps);
    if (status) {
        return status;
    }
    batch.copies.used = 0;
    batch.copies.fill = 0;
    batch.words = 0;
    batch.open = true;
    batch.id += batch.id == 0xffffffffu ? 2u : 1u;
    batch.count = 0;
    batch.surfaces = 0;
    batch.cost = FRAME_FIXED;
    if (gfx2_sync_pending(&box)) {
        uint32_t xy = AEVUM_PACK_XY(box.left, box.top);
        Gfx2Transfer copy = {GFX2_OP_COPY, GFX2_SLOT_RASTER_FRONT, GFX2_SLOT_RASTER, xy, xy,
                             AEVUM_PACK_XY(box.right - box.left, box.bottom - box.top), 0, 0, 0};
        append(&copy, gfx2_charge(&copy), false);
    }
    return AEVUM_DEVICE_OK;
}

/* A batch that is taken gets first the entries of a submitted queue that no batch has yet
 * (v2_queue.c), so what is drawn from now on follows them. They may fill it. It is then flushed,
 * and the next batch is waited for. */
static AevumDeviceStatus batch_open(bool sleeps)
{
    AevumDeviceStatus status = AEVUM_DEVICE_OK;

    while (status == AEVUM_DEVICE_OK && !batch.open) {
        status = batch_take(sleeps);
        if (status == AEVUM_DEVICE_OK) {
            (void)gfx2_queue_feed();
        }
    }
    return status;
}

/* A buffered session's committed flip: what is recorded from now on draws the page that the flip
 * frees, so the session's front page, its damage lists and its count of presents move here, as
 * the V1 driver moves them when its flip retires. */
static void flipped(void)
{
    gfx_state.front ^= 1u;
    gfx_damage_advance();
    ++gfx_state.presents;
}

/* Closes the part and commits it, alone or with the scene part, whose flip is bit 1 of `flip`.
 * Keep the batch on BUSY or an interrupted handover. Otherwise its frame is committed
 * or the device refused the list and it is discarded. */
AevumDeviceStatus gfx2_batch_commit(uint32_t part, uint32_t flip, bool step, uint32_t *stamp)
{
    bool raster = (flip & 1u) != 0;

    AevumDeviceStatus status = gfx2_owner_slot(!step && GFX_CAN_SLEEP());
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    AEVUM_GFX2_LIST[GFX2_OWNER_FIRST + batch.words] = GFX2_JUMP(GFX2_SCENE_GATE);
    status = step ? gfx2_commit_start(part, flip, stamp) : gfx2_commit(part, flip, stamp);
    if (status == AEVUM_DEVICE_BUSY || (status == AEVUM_DEVICE_CONFLICT && !gfx2_epoch_current())) {
        return status;
    }
    if (status == AEVUM_DEVICE_OK) {
        gfx2_history_frame(batch.keys, batch.surfaces, batch.commands, batch.count, raster);
    }
    gfx2_batch_close();
    if (status == AEVUM_DEVICE_OK) {
        flight_note(*stamp);
        gfx2_sync_flushed(raster);
        if (raster && gfx_state.route != 0) {
            flipped();
        }
    }
    return status;
}

/* A buffered session commits when it has drawing or presents. A direct session commits only
 * drawing, or shows what a frame without a flip drew, and every such frame flips, so its
 * drawing shows (ruling G3). */
static AevumDeviceStatus flush(uint32_t flags, bool step, uint32_t *fence)
{
    bool sleeps = !step && GFX_CAN_SLEEP();
    /* What is left of a submitted queue goes into a batch first, so the flush commits it and
     * its fence is the queue's last frame (v2_queue.c). */
    AevumDeviceStatus status = gfx2_queue_drain(sleeps);
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    bool drawing = batch.open && batch.count != 0;
    bool flip = gfx_state.route == 0 ? drawing || gfx2_sync_unshown() : (flags & AEVUM_GFX_FLIP) != 0;
    uint32_t stamp = gfx2_state.issued;

    if (drawing || flip) {
        status = batch_open(sleeps);
        if (status == AEVUM_DEVICE_OK) {
            status = gfx2_batch_commit(GFX2_PART_OWNER, flip ? 1u : 0u, step, &stamp);
        }
        if (status != AEVUM_DEVICE_OK) {
            return status;
        }
    }
    if (fence) {
        *fence = stamp;
    }
    return AEVUM_DEVICE_OK;
}

AevumDeviceStatus gfx2_flush(uint32_t flags, uint32_t *fence)
{
    return flush(flags, false, fence);
}

AevumDeviceStatus gfx2_flush_step(uint32_t flags, uint32_t *fence)
{
    return flush(flags, true, fence);
}

/* A full batch becomes a frame without a flip, which draws the back page and leaves the display
 * as it is (ruling F8). A session that has lost the display commits nothing. */
AevumDeviceStatus gfx2_flush_full(bool sleeps)
{
    uint32_t stamp;

    if (!gfx2_route_current()) {
        return AEVUM_DEVICE_CONFLICT;
    }
    return gfx2_batch_commit(GFX2_PART_OWNER, 0, !(sleeps && GFX_CAN_SLEEP()), &stamp);
}

static bool fits(uint32_t transfers, uint32_t cost)
{
    uint32_t total = batch.count + transfers;
    if (total > GFX2_OWNER_SLOTS + GFX2_SCENE_SLOTS || batch.cost + cost > GFX2_PART_COST) {
        return false;
    }
    /* A lease can begin after the batch was opened. Recheck before crossing into slot 32. */
    if (total > GFX2_OWNER_SLOTS && transfers != 0 && SceneLessee() != 0) {
        return false;
    }
    return true;
}

/* A reservation that an empty batch cannot hold is busy for good: the caller records less at a
 * time. */
AevumDeviceStatus gfx2_reserve(uint32_t transfers, uint32_t cost, bool sleeps)
{
    sleeps = sleeps && GFX_CAN_SLEEP();
    if (batch.open && transfers && gfx_state.opened && !gfx_state.scene &&
        program_limit() == 0xF0000000u && fits(transfers, cost)) {
        AevumDeviceStatus slot = gfx2_session_slot();
        return slot == AEVUM_DEVICE_BUSY ? gfx2_owner_slot(sleeps) : slot;
    }
    if (!gfx2_route_current()) {
        return AEVUM_DEVICE_CONFLICT;
    }
    AevumDeviceStatus status = batch_open(sleeps);

    if (status == AEVUM_DEVICE_OK && !fits(transfers, cost)) {
        status = gfx2_flush_full(sleeps);
        /* A queue submit stops at its first commit (G17), even if the renderer
         * has already started it by the time we could take another batch. */
        if (status == AEVUM_DEVICE_OK && gfx2_queue_feeding()) {
            return AEVUM_DEVICE_BUSY;
        }
        if (status == AEVUM_DEVICE_OK) {
            status = batch_open(sleeps);
        }
        if (status == AEVUM_DEVICE_OK && !fits(transfers, cost)) {
            status = AEVUM_DEVICE_BUSY;
        }
    }
    /* A zero reservation probes the batch without writing any descriptors.
     * Queue submission must still be able to retry a full batch's commit. */
    if (status == AEVUM_DEVICE_OK && transfers != 0 && gfx2_slot_busy()) {
        return gfx2_owner_slot(sleeps);
    }
    return status;
}

/* A surface the batch already names keeps its slot. The slot is written at once: the part is
 * disarmed, and gfx2_slot_write keeps it complete or invalid for any other session's commit. */
uint32_t gfx2_surface(const GfxSurface *surface, uint32_t format)
{
    uint32_t role = surface->raster ? GFX2_ROLE_RASTER_BACK : 0u;
    Gfx2SurfaceKey key = {surface->base, surface->width | surface->height << 16, surface->stride,
                      GFX2_SURFACE_WORD3(format, role)};
    uint32_t words[AEVUM_GFX2_SLOT_WORDS] = {key.base, key.size, key.stride, key.word3};

    /* The whole page is the raster surface itself. */
    if (surface->raster && surface->base == 0 && surface->width == gfx_state.width &&
        surface->height == gfx_state.height) {
        return GFX2_SLOT_RASTER;
    }
    if (!batch.open) {
        return 0;
    }
    for (uint32_t i = 0; i < batch.surfaces; i++) {
        if (memcmp(&batch.keys[i], &key, sizeof(key)) == 0) {
            return GFX2_SLOT_OWNER_SURFACES + i;
        }
    }
    if (batch.surfaces == GFX2_OWNER_SURFACES) {
        return 0;
    }
    gfx2_slot_write(GFX2_SLOT_OWNER_SURFACES + batch.surfaces, words);
    batch.keys[batch.surfaces] = key;
    return GFX2_SLOT_OWNER_SURFACES + batch.surfaces++;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
