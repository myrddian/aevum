/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "v2_hold.h"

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
    if (!store->prior && __builtin_rdctx(7) != 0) {
        store->prior = (uint8_t *)PagesTake(STORE_PAGES);
    }
    if (!store->prior) {
        return false;
    }
    uint32_t offset = index * CHUNK;
    if (__builtin_moveb(store->prior + offset, store->data + offset, CHUNK) != 0) {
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
        if (!store->data && __builtin_rdctx(7) != 0) {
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

void gfx2_hold_scene(const Gfx2Scene *scene)
{
    if (!saved.front && __builtin_rdctx(7) != 0) {
        saved.front = (Front *)PagesTake((sizeof(Front) + 4095u) / 4096u);
    }
    if (!saved.front || ++saved.version == 0) {
        saved.full = true;
        return;
    }
    if (__builtin_moveb((uint8_t *)&saved.front->scene, (const uint8_t *)scene, sizeof(*scene)) != 0) {
        saved.full = true;
        return;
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

/* Also tested inside each replay write span, including the upload and COMMIT spans. */
bool gfx2_epoch_current(void)
{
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
