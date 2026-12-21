/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "v2_hold.h"
#include "../include/address_limit.h"

#include <cons32_gfx2.h>
#include <string.h>

/* The owner's side of kernel ABI v9. The kernel restores the display registers, binds
 * cleared pages and raises GraphicsEpoch. The working banks and every VRAM byte are ours
 * to rebuild. No state here belongs to a pane, a lessee, LIBG2 or the V1 hardware driver. */
#define STORE_BYTES 65536u
#define STORE_RUNS 5u /* four for tiles, one for the two maps */
#define STORE_PAGES 16u
#define CHUNK CONS32_GFX2_UPLOAD_CHUNK
#define CHUNKS (STORE_BYTES / CHUNK)

typedef struct {
    uint8_t *data, *prior;
    uint32_t version[CHUNKS];
    bool used[CHUNKS];
} Store;

typedef struct {
    Gfx2Scene scene;
    SceneCopper copper;
} Front;

typedef struct {
    uint32_t epoch, version;
    Front *front;
    Store stores[STORE_RUNS];
    uint32_t palette[2][256];
    bool full, lost;
} Hold;

static Hold saved;

/* Copy on the first edit of a chunk after a scene submit. The submitted scene and
 * the next draft can then read different bytes at the same tile or map address. */
static bool preserve(Store *store, uint32_t index)
{
    if (!saved.front || store->version[index] == saved.version) {
        return true;
    }
    if (!store->prior && GFX_CAN_SLEEP()) {
        store->prior = (uint8_t *)PagesTake(STORE_PAGES);
    }
    if (!store->prior) {
        return false;
    }
    uint32_t offset = index * CHUNK;
    if (__builtin_movew((uint32_t *)(store->prior + offset),
                        (const uint32_t *)(store->data + offset), CHUNK / 4u) != 0) {
        return false;
    }
    store->version[index] = saved.version;
    return true;
}

/* Preserve only written chunks. An unaligned halfword at a map endpoint changes its own
 * two bytes, even if the actual store COPY still waits in the scene staging area. */
static void remember(uint32_t address, const uint8_t *bytes, uint32_t length)
{
    while (length != 0 && !saved.full) {
        Store *store = &saved.stores[(address - GFX2_TILE_STORE) / STORE_BYTES];
        uint32_t offset = address % STORE_BYTES;
        uint32_t index = offset / CHUNK;
        uint32_t n = CHUNK - offset % CHUNK;
        if (n > length) {
            n = length;
        }
        if (!store->data && GFX_CAN_SLEEP()) {
            store->data = (uint8_t *)PagesTake(STORE_PAGES);
        }
        if (!store->data || (store->used[index] && !preserve(store, index))) {
            saved.full = true;
            return;
        }
        if (!store->used[index] && n < CHUNK) {
            memset(store->data + index * CHUNK, 0, CHUNK);
        }
        store->used[index] = true;
        if (n == 2u) {
            store->data[offset] = bytes[0];
            store->data[offset + 1u] = bytes[1];
        } else if (__builtin_moveb(store->data + offset, bytes, n) != 0) {
            saved.full = true;
            return;
        }
        bytes += n;
        length -= n;
        address += n;
    }
}

static void retain(uint32_t address, const uint32_t *words, uint32_t bytes)
{
    if (address >= GFX2_RASTER_STAGING) {
        gfx2_history_upload(address, words, bytes);
    } else if (address >= GFX2_TILE_STORE && address < GFX2_SCENE_STAGING) {
        remember(address, (const uint8_t *)words, bytes);
    }
}

void gfx2_hold_map(uint32_t address, uint32_t value)
{
    if (gfx_state.retain) {
        uint8_t bytes[2] = {(uint8_t)value, (uint8_t)(value >> 8)};
        remember(address, bytes, 2);
    }
}

void gfx2_hold_palette(uint32_t bank, uint32_t index, uint32_t rgb)
{
    saved.palette[bank][index] = 0x80000000u | rgb;
}

void gfx2_hold_scene(Gfx2Scene *scene)
{
    if (!saved.front && GFX_CAN_SLEEP()) {
        saved.front = (Front *)PagesTake((sizeof(Front) + 4095u) / 4096u);
    }
    if (!saved.front || ++saved.version == 0) {
        saved.full = true;
        return;
    }
    Gfx2Scene *front = &saved.front->scene;
    /* Snapshot the control words every time. Disabled sprites need no
     * payload until the setter enables them again. Only a successful
     * submit consumes the change mask, including edits from a failed one. */
    uint32_t words = ((uint32_t)scene->sprites - (uint32_t)scene) / 4u;
    if (__builtin_movew((uint32_t *)front, (const uint32_t *)scene, words)) {
        saved.full = true;
        return;
    }
    for (uint32_t w = 0; w < GFX2_SPRITES / 32u; w++) {
        uint32_t pending = scene->changed[w] & scene->enabled[w];
        for (uint32_t i = w * 32u; pending; i++, pending >>= 1) {
            if (!(pending & 1u)) {
                continue;
            }
            if (__builtin_movew(front->sprites[i], scene->sprites[i], GFX2_SPRITE_WORDS)) {
                saved.full = true;
                return;
            }
            front->kind[i] = scene->kind[i];
            front->cost[i] = scene->cost[i];
            front->rows[i] = scene->rows[i];
            front->source[i] = scene->source[i];
            front->end[i] = scene->end[i];
        }
        scene->changed[w] = 0;
    }
    gfx2_copy_copper(&saved.front->copper);
}

void gfx2_hold_open(void)
{
    saved.epoch = GraphicsEpoch();
    gfx_state.epoch_current = gfx2_epoch_current;
    gfx_state.retain = retain;
    (void)GraphicsRestores(1);
}

void gfx2_hold_close(void)
{
    gfx_state.epoch_current = NULL;
    gfx_state.retain = NULL;
    (void)GraphicsRestores(0);
    if (saved.front) {
        PagesGive((uint32_t)saved.front);
    }
    for (uint32_t i = 0; i < STORE_RUNS; i++) {
        if (saved.stores[i].data) {
            PagesGive((uint32_t)saved.stores[i].data);
        }
        if (saved.stores[i].prior) {
            PagesGive((uint32_t)saved.stores[i].prior);
        }
    }
    memset(&saved, 0, sizeof(saved));
    gfx2_history_reset();
}

bool gfx2_submit_once(uint32_t part, uint32_t flip, uint32_t *result)
{
    if (!gfx_state.opened || gfx_state.scene || saved.lost || program_limit() != 0xF0000000u ||
        gfx_state.owner != program_task_id()) {
        return false;
    }
    result[0] = gfx2_state.scene_size;
    return DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_SUBMIT, part | (flip << 2), saved.epoch,
                         (uint32_t)result) == 1;
}

int32_t gfx2_session_settle(void)
{
    if (program_limit() != 0xF0000000u || !gfx_state.opened || gfx_state.scene || saved.lost ||
        gfx_state.owner != program_task_id()) {
        return 0;
    }
    uint32_t flags = (gfx_state.raster << 2) | (gfx_state.mode << 8);
    return DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_SETTLE, gfx2_state.commit_seq, saved.epoch, flags);
}

bool gfx2_session_take(uint32_t flags)
{
    if (program_limit() != 0xF0000000u || !gfx_state.opened || gfx_state.scene ||
        gfx2_state.settling || saved.lost || gfx_state.owner != program_task_id()) {
        return false;
    }
    flags |= (gfx_state.raster << 2) | (gfx_state.mode << 8);
    return DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_TAKE, gfx2_state.issued, saved.epoch, flags) == 1;
}

bool gfx2_session_current(void)
{
    uint32_t flags = 3u | (gfx_state.raster << 2) | (gfx_state.mode << 8);
    return !saved.lost &&
           DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_SESSION, gfx_state.owner, saved.epoch, flags) == 0;
}

/* An open batch with enough room can reserve without a second
 * protected transition to read the commit slot. */
Cons32DeviceStatus gfx2_session_slot(void)
{
    uint32_t flags = 3u | GFX_SESSION_SLOT | (gfx_state.raster << 2) | (gfx_state.mode << 8);
    if (saved.lost) {
        return CONS32_DEVICE_CONFLICT;
    }
    int32_t status = DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_SESSION, gfx_state.owner, saved.epoch, flags);
    return !status || status == CONS32_DEVICE_BUSY ? status : CONS32_DEVICE_CONFLICT;
}

/* A live owner polling a settled frame can check its binding and the
 * fence from one snapshot. Never reuse that answer across a wait. */
Cons32DeviceStatus gfx2_session_poll(uint32_t stamp, uint32_t event)
{
    if (saved.lost || gfx_state.owner != program_task_id()) {
        return CONS32_DEVICE_CONFLICT;
    }
    uint32_t flags = GFX_POLL_ROUTE | (gfx_state.raster << 2) | (gfx_state.mode << 8);
    if (event == CONS32_GFX_FRAME_PUBLISHED) {
        flags |= GFX_POLL_PUBLISHED;
    }
    return DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_POLL, stamp, saved.epoch, flags);
}

/* Also tested inside each replay write span, including the upload and COMMIT spans. */
bool gfx2_epoch_current(void)
{
    if (program_limit() == 0xF0000000u) {
        return !saved.lost &&
               DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_SESSION, gfx_state.owner, saved.epoch, 1) == 0;
    }
    return GraphicsOwned() && GraphicsEpoch() == saved.epoch && !saved.lost;
}

static Cons32DeviceStatus restore_stores(bool edits)
{
    for (uint32_t i = 0; i < STORE_RUNS; i++) {
        Store *store = &saved.stores[i];
        if (!store->data) {
            continue;
        }
        for (uint32_t j = 0; j < CHUNKS; j++) {
            bool changed = saved.front && store->version[j] == saved.version;
            if (store->used[j] && (!edits || changed)) {
                uint32_t address = GFX2_TILE_STORE + i * STORE_BYTES + j * CHUNK;
                uint8_t *data = changed && !edits ? store->prior : store->data;
                Cons32DeviceStatus status = gfx2_upload(address, data + j * CHUNK, CHUNK, NULL);
                if (edits) {
                    gfx2_residency_touch(address, CHUNK);
                }
                if (status != CONS32_DEVICE_OK) {
                    return status;
                }
            }
        }
    }
    return CONS32_DEVICE_OK;
}

static void restore_palette(void)
{
    for (uint32_t i = 0; i < 256u; i++) {
        uint32_t raster = saved.palette[0][i], scene = saved.palette[1][i];
        if (raster || scene) {
            uint32_t enabled = gfx_irq_save();
            if (gfx2_epoch_current()) {
                if (raster) {
                    CONS32_PALETTE[i] = raster & 0xffffffu;
                }
                if (scene) {
                    CONS32_SCENE_PALETTE[i] = scene & 0xffffffu;
                }
            }
            gfx_irq_restore(enabled);
        }
    }
}

/* Interruption by a second handover leaves the history intact for a fresh attempt. An
 * incomplete log, or a failure with the same epoch, needs a close and a new session. */
Cons32DeviceStatus gfx2_recover(bool sleeps)
{
    /* A stable protected session needs one snapshot of task, claim and
     * epoch. The slow path still rechecks everything before a replay. */
    if (program_limit() == 0xF0000000u &&
        DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_SESSION, gfx_state.owner, saved.epoch, 1) == 0) {
        return saved.lost ? CONS32_DEVICE_LOST : CONS32_DEVICE_OK;
    }
    uint32_t enabled = gfx_irq_save();
    uint32_t epoch = GraphicsEpoch();
    if (!GraphicsOwned()) {
        gfx_irq_restore(enabled);
        return CONS32_DEVICE_CONFLICT;
    }
    if (saved.lost || epoch == saved.epoch) {
        gfx_irq_restore(enabled);
        return saved.lost ? CONS32_DEVICE_LOST : CONS32_DEVICE_OK;
    }
    if (!enabled || gfx_state.job.kind != GFX_NONE) {
        gfx_irq_restore(enabled);
        return CONS32_DEVICE_BUSY;
    }
    if (saved.full || gfx2_history_full() || SceneLessee() != 0) {
        saved.lost = true;
        gfx_irq_restore(enabled);
        return CONS32_DEVICE_LOST;
    }
    if (!sleeps) {
        gfx_irq_restore(enabled);
        return CONS32_DEVICE_BUSY;
    }
    if ((*CONS32_GFX2_CONTROL & CONS32_GFX2_ONCE) == 0 ||
        *CONS32_VIDEO_RASTER != gfx_state.raster || *CONS32_MODE != gfx_state.mode) {
        gfx_irq_restore(enabled);
        return CONS32_DEVICE_CONFLICT;
    }
    saved.epoch = epoch;
    gfx_state.retain = NULL;
    gfx2_rebind();
    gfx_irq_restore(enabled);

    restore_palette();
    Cons32DeviceStatus status = restore_stores(false);
    if (status == CONS32_DEVICE_OK) {
        status = gfx2_history_replay();
    }
    if (status == CONS32_DEVICE_OK && saved.front) {
        SceneCopper *copper = &saved.front->copper;
        SceneCopper *draft = gfx2_exchange_copper(copper->count ? copper : NULL);
        status = gfx2_replay_scene(&saved.front->scene);
        (void)gfx2_exchange_copper(draft);
        if (status == CONS32_DEVICE_OK) {
            status = restore_stores(true);
        }
    }
    if (status == CONS32_DEVICE_OK) {
        gfx2_batch_rewrite();
    }
    gfx_state.retain = retain;
    if (!gfx2_epoch_current()) {
        return CONS32_DEVICE_CONFLICT;
    }
    saved.lost = status != CONS32_DEVICE_OK;
    gfx_state.front = CONS32_GFX2_RASTER_FRONT(*CONS32_GFX2_STATUS);
    return saved.lost ? CONS32_DEVICE_LOST : CONS32_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
