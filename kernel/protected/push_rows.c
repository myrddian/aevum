/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"
#include "../gfx_device.h"
#include "../driver_request.h"
#include "../seq_internal.h"
#include <cons32_gfx2.h>
#include <cons32_device.h>
#include <gfx_working_set.h>

/* A single resident page, translated while the exit vector holds IRQs off.
 * A crossing or absent page declines the optimisation before any OPEN. */
static uint32_t resident(PProcess *p, uint32_t va, uint32_t bytes)
{
    if ((va & 3u) || (va & (PAGE_SIZE - 1u)) > PAGE_SIZE - bytes) {
        return 0;
    }
    return protected_translate(p, va, PTE_V | PTE_U);
}

/* PUSH(src, {vram, width, rows, stride}, epoch). Source rows are packed.
 * Bound the masked work to four OPENs and at most one upload chunk in
 * total. Each row still goes through the page tracker and hardware OPEN.
 * Zero invites a guarded retry. Never replay an accepted prefix. */
int32_t protected_push_rows(const uint32_t *args)
{
    PProcess *p = protected_current();
    const uint32_t *d = (const uint32_t *)resident(p, args[1], 16u);

    if (!d || !gfx_device_v2 || !graphics_owned(p->task) || args[2] != GraphicsEpoch()) {
        return 0;
    }
    uint32_t dst = d[0], width = d[1], rows = d[2], stride = d[3];
    if (!rows || rows > GFX_PUSH_ROWS || !width || width > CONS32_GFX2_UPLOAD_CHUNK ||
        rows * width > CONS32_GFX2_UPLOAD_CHUNK || ((width | stride | dst) & 3u) || stride < width) {
        return 0;
    }
    uint32_t capacity = *CONS32_GFX2_VRAM_SIZE;
    if (dst >= capacity || stride > capacity || width > capacity - dst ||
        (rows - 1u) * stride > capacity - dst - width) {
        return 0;
    }
    uint32_t src = resident(p, args[0], width * rows);
    if (!src) {
        return 0;
    }
    for (uint32_t i = 0; i < rows; i++) {
        if (GraphicsUploadOpen(dst, width)) {
            return i;
        }
        if (__builtin_movew((volatile uint32_t *)CONS32_GFX2_UPLOAD_WINDOW, (const uint32_t *)src, width / 4u)) {
            *CONS32_GFX2_UPLOAD_CONTROL = CONS32_GFX2_UPLOAD_ABORT;
            return GFX_PUSH_ERROR | i;
        }
        src += width;
        dst += stride;
    }
    return rows;
}

/* All addresses and conditions must be checked before STOP. The output
 * page cannot be revoked across this non-sleeping syscall. Read the
 * published stamp before the started stamp, as in gfx2_fences_note. */
int32_t protected_submit(const uint32_t *a)
{
    PProcess *p = protected_current();
    uint32_t va = a[2];
    if ((va & 3u) || (va & (PAGE_SIZE - 1u)) > PAGE_SIZE - 12u) {
        return 0;
    }
    uint32_t *out = (uint32_t *)protected_translate(p, va, PTE_V | PTE_U | PTE_W);
    if (!out || !gfx_device_v2 || !graphics_owned(p->task) || a[1] != GraphicsEpoch()) {
        return 0;
    }
    uint32_t state = CONS32_GFX2_COMMIT_STATE(*CONS32_GFX2_STATUS);
    if (state == CONS32_GFX2_COMMIT_VALIDATING || state == CONS32_GFX2_COMMIT_PENDING ||
        CONS32_GFX2_UPLOAD_STATE(*CONS32_GFX2_UPLOAD_STATUS) != CONS32_GFX2_UPLOAD_IDLE ||
        !gfx_prepare_gates(a[0] & 3u, a[0] >> 2, out[0])) {
        return 0;
    }
    out[0] = GraphicsCommit();
    out[1] = *CONS32_GFX2_PUBLISHED_COMMIT;
    out[2] = *CONS32_GFX2_FRAME_COMMIT;
    return 1;
}

/* A checked working-bank span replaces separate SESSION and MOVEW
 * exits. Stop at the descriptor/list boundary and never touch MMIO
 * outside those two arrays. A missing source falls back before writing. */
int32_t protected_bank(const uint32_t *a)
{
    PProcess *p = protected_current();
    uint32_t offset = a[1] & 0xffffu;
    uint32_t words = a[1] >> 16;
    uint32_t slots = CONS32_GFX2_SLOTS * CONS32_GFX2_SLOT_WORDS;
    uint32_t end = offset < slots ? slots : slots + CONS32_GFX2_LIST_WORDS;

    if (!machine_compact || !gfx_device_v2 || !words || words > 16u || offset + words > end ||
        !graphics_owned(p->task) || a[2] != GraphicsEpoch() || SceneLessee()) {
        return 0;
    }
    uint32_t src = resident(p, a[0], words * 4u);
    if (!src) {
        return 0;
    }
    return __builtin_movew(CONS32_GFX2_SLOT(0) + offset, (const uint32_t *)src, words) ? -1 : 1;
}

/* Compact raw lists have no scene gates. Claim, slot and destination
 * checks precede all writes. A refusal here is safe to retry through
 * the ordinary guarded path. Once submitted, never replay the list. */
int32_t protected_raw(const uint32_t *a)
{
    PProcess *p = protected_current();
    uint32_t va = a[2];
    if (!machine_compact || !gfx_device_v2 || a[0] > 1u || (va & 3u) ||
        (va & (PAGE_SIZE - 1u)) > PAGE_SIZE - 12u || !graphics_owned(p->task) ||
        a[1] != GraphicsEpoch() || SceneLessee()) {
        return 0;
    }
    uint32_t *out = (uint32_t *)protected_translate(p, va, PTE_V | PTE_U | PTE_W);
    uint32_t state = CONS32_GFX2_COMMIT_STATE(*CONS32_GFX2_STATUS);
    if (!out || state == CONS32_GFX2_COMMIT_VALIDATING || state == CONS32_GFX2_COMMIT_PENDING ||
        CONS32_GFX2_UPLOAD_STATE(*CONS32_GFX2_UPLOAD_STATUS) != CONS32_GFX2_UPLOAD_IDLE) {
        return 0;
    }
    CONS32_GFX2_SLOT(0)[GFX2_FRAME_FLAGS] = GFX2_FRAME_RASTER_VALID | (a[0] ? GFX2_FRAME_FLIP_RASTER : 0);
    *CONS32_GFX2_CONTROL = CONS32_GFX2_STOP | CONS32_GFX2_ONCE;
    out[0] = GraphicsCommit();
    if (CONS32_GFX2_COMMIT_STATE(*CONS32_GFX2_STATUS) != CONS32_GFX2_COMMIT_PENDING) {
        return 1;
    }
    *CONS32_GFX2_CONTROL = CONS32_GFX2_ONCE;
    out[1] = *CONS32_GFX2_PUBLISHED_COMMIT;
    out[2] = *CONS32_GFX2_FRAME_COMMIT;
    return 2;
}

/* A maximum of eight glyph rows and 256 words on the masked exit
 * stack. A zero stride repeats a capped row. Stage every translation
 * before a write so a missing page can use the ordinary MOVEW path. */
int32_t protected_glyph_rows(const uint32_t *a)
{
    PProcess *p = protected_current();
    uint32_t x = a[0] & 255u, y = (a[0] >> 8) & 255u;
    uint32_t rows = (a[0] >> 16) & 255u, width = 1u + (a[0] >> 24);
    const uint32_t *d = (const uint32_t *)resident(p, a[1], 8u);
    uint32_t src[8];

    if (!d || machine_compact || !gfx_device_v2 || !graphics_owned(p->task) || a[2] != GraphicsEpoch() ||
        !rows || rows > 8 || x + width > 128u || y + rows > 96u || rows * width > 256u) {
        return 0;
    }
    uint32_t va = d[0], stride = d[1];
    if (stride > 65536u || va > 0xffffffffu - (rows - 1u) * stride * 4u) {
        return 0;
    }
    for (uint32_t i = 0; i < rows; i++) {
        src[i] = i && !stride ? src[0] : resident(p, va + i * stride * 4u, width * 4u);
        if (!src[i]) {
            return 0;
        }
    }
    for (uint32_t i = 0; i < rows; i++) {
        if (__builtin_movew(CONS32_GLYPH_MAP + (y + i) * 128u + x, (uint32_t *)src[i], width)) {
            return CONS32_DEVICE_REFUSED;
        }
    }
    return 1;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
