/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "v2_hold.h"

#include <string.h>

/* A record never crosses a pool run. A frame stores only the surface keys and transfers it
 * uses. Uploads keep their bytes here because the next batch can reuse a staging address or
 * overwrite a bitmap the last frame drew from. See spec/abi/libgfx-v3.md#holds-on-v2. */
#define RUN_PAGES 16u
#define RUN_BYTES (RUN_PAGES * 4096u)
#define RUN_LIMIT 32u

typedef struct {
    uint32_t bytes;
    uint32_t frame;
    uint32_t address; /* VRAM destination for an upload, 0 or 1 (flip) for a frame */
    uint32_t surfaces;
} Record;

typedef struct {
    uint8_t *base;
    uint32_t used, last;
    bool bitmap;
} Run;

typedef struct {
    Run runs[RUN_LIMIT];
    uint32_t count, frame;
    uint32_t clear, keep; /* last full replacement and first frame still needed */
    bool pinned, full;
} History;

static History logbook;

void gfx2_history_reset(void)
{
    for (uint32_t i = 0; i < logbook.count; i++) {
        PagesGive((uint32_t)logbook.runs[i].base);
    }
    memset(&logbook, 0, sizeof(logbook));
}

bool gfx2_history_full(void)
{
    return logbook.full;
}

/* Reuse whole retired runs. A run containing bitmap uploads stays in order, since later
 * transfers may still read them. The replay skips retired raster work in such runs too. */
static Run *extend(void)
{
    uint32_t n = logbook.count;
    Run *runs = logbook.runs;
    uint8_t *base = NULL;

    for (uint32_t i = 0; i < n; i++) {
        if (runs[i].last < logbook.keep && !runs[i].bitmap) {
            base = runs[i].base;
            for (uint32_t j = i + 1u; j < n; j++) {
                runs[j - 1u] = runs[j];
            }
            n--;
            break;
        }
    }
    if (!base && n < RUN_LIMIT && __builtin_rdctx(7) != 0) {
        base = (uint8_t *)PagesTake(RUN_PAGES);
    }
    if (!base) {
        logbook.full = true;
        return NULL;
    }
    Run fresh = {base, 0, 0, false};
    runs[n] = fresh;
    logbook.count = n + 1u;
    return &runs[n];
}

static Record *reserve(uint32_t address, uint32_t bytes, uint32_t surfaces)
{
    if (logbook.full) {
        return NULL;
    }
    Run *run = logbook.count ? &logbook.runs[logbook.count - 1u] : NULL;
    if (!run || sizeof(Record) + bytes > RUN_BYTES - run->used) {
        run = extend();
        if (!run) {
            return NULL;
        }
    }
    Record *record = (Record *)(run->base + run->used);
    record->frame = logbook.frame;
    record->bytes = bytes;
    record->surfaces = surfaces;
    record->address = address;
    run->used += sizeof(Record) + bytes;
    run->last = logbook.frame;
    if (address >= GFX2_BITMAP_BASE) {
        run->bitmap = true;
    }
    return record;
}

void gfx2_history_upload(uint32_t address, const uint32_t *words, uint32_t bytes)
{
    Record *record = reserve(address, bytes, 0);
    if (record && __builtin_movew((uint32_t *)(record + 1), words, bytes / 4u) != 0) {
        logbook.full = true;
    }
}

/* Only discard a prefix after two adjacent flips each start by replacing the entire
 * back page. A direct batch can have a front-to-back sync before the replacement. Once
 * drawing targets a bitmap, keep its input history too, including any raster it sampled. */
static void compact(const Gfx2SurfaceKey *keys, uint32_t surfaces,
                    const Gfx2Transfer *commands, uint32_t count, bool flip)
{
    if (logbook.pinned) {
        return;
    }
    for (uint32_t i = 0; i < count; i++) {
        uint32_t slot = commands[i].destination;
        if (slot >= GFX2_SLOT_OWNER_SURFACES && slot < GFX2_SLOT_OWNER_SURFACES + surfaces &&
            keys[slot - GFX2_SLOT_OWNER_SURFACES].base >= GFX2_BITMAP_BASE) {
            logbook.pinned = true;
            return;
        }
    }
    uint32_t first = count && commands[0].source == GFX2_SLOT_RASTER_FRONT ? 1u : 0u;
    const Gfx2Transfer *t = commands + first;
    if (flip && first < count && t->op == GFX2_OP_FILL && t->destination == GFX2_SLOT_RASTER &&
        t->mode == CONS32_GFX_REPLACE && t->dst_xy == 0 &&
        t->size == CONS32_PACK_XY(gfx_state.width, gfx_state.height)) {
        if (logbook.clear + 1u == logbook.frame) {
            logbook.keep = logbook.clear;
        }
        logbook.clear = logbook.frame;
    }
}

void gfx2_history_frame(const Gfx2SurfaceKey *keys, uint32_t surfaces,
                        const Gfx2Transfer *commands, uint32_t count, bool flip)
{
    uint32_t header = surfaces * sizeof(*keys);
    uint32_t bytes = count * sizeof(*commands);
    Record *record = reserve(flip ? 1u : 0u, header + bytes, surfaces);
    if (!record) {
        return;
    }
    uint8_t *data = (uint8_t *)(record + 1);
    if ((header && __builtin_moveb(data, (const uint8_t *)keys, header) != 0) ||
        (bytes && __builtin_moveb(data + header, (const uint8_t *)commands, bytes) != 0)) {
        logbook.full = true;
        return;
    }
    compact(keys, surfaces, commands, count, flip);
    if (++logbook.frame == 0) {
        logbook.full = true;
    }
}

static Cons32DeviceStatus replay(const Record *record)
{
    const uint8_t *data = (const uint8_t *)(record + 1);
    if (record->address < GFX2_BITMAP_BASE && record->frame < logbook.keep) {
        return CONS32_DEVICE_OK;
    }
    if (record->address > 1u) {
        return gfx2_upload(record->address, data, record->bytes, NULL);
    }
    const Gfx2SurfaceKey *keys = (const Gfx2SurfaceKey *)data;
    uint32_t bytes = record->bytes - record->surfaces * sizeof(*keys);
    const Gfx2Transfer *commands = (const Gfx2Transfer *)(keys + record->surfaces);

    return gfx2_replay_frame(keys, record->surfaces, commands, bytes / sizeof(*commands),
                             record->address != 0);
}

Cons32DeviceStatus gfx2_history_replay(void)
{
    for (uint32_t i = 0; i < logbook.count; i++) {
        Run *run = &logbook.runs[i];
        for (uint32_t at = 0; at < run->used;) {
            const Record *record = (const Record *)(run->base + at);
            Cons32DeviceStatus status = replay(record);
            if (status != CONS32_DEVICE_OK) {
                return status;
            }
            at += sizeof(Record) + record->bytes;
        }
    }
    return CONS32_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
