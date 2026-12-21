/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <cons32_gfx2.h>
#include <kernel.h>
#include <gfx_working_set.h>
#include <stdint.h>

#include "ptest.h"

/* Graphics from user mode (ADR 0076): the DI, EI and RDCTX that the graphics libraries use, which
 * the kernel emulates, and the driver's PROBE; then, on a Graphics V2 machine, a slot word through
 * the trapped windows, an upload through the UPLOAD request and the commit pair through RESULT. */

#define UPLOAD_WORDS 64u
#define SETTLE_FRAMES 8u
#define VRAM_TAIL 4096u /* the upload goes this far below the end of VRAM */
#define BLOCK_WORDS 8u

static uint32_t upload_words[UPLOAD_WORDS];

/* DI, RDCTX 7, EI, RDCTX 2 and RDCTX 3: five emulated instructions, which the test kernel counts. */
static int32_t check_instructions(void)
{
    uint32_t enabled;
    uint32_t limit;
    uint32_t base;

    __builtin_di();
    enabled = __builtin_rdctx(7);
    __builtin_ei();
    limit = __builtin_rdctx(2);
    base = __builtin_rdctx(3);
    if (enabled != 1u || limit == 0 || base <= limit) {
        return 90;
    }
    if (DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PROBE, 0, 0, 0) != 1 ||
        DriverRequest(DRIVER_GRAPHICS, 99u, 0, 0, 0) != KERR_NO_SERVICE ||
        DriverRequest(99u, GFX_REQUEST_PROBE, 0, 0, 0) != KERR_NO_SERVICE) {
        return 91;
    }
    return 0;
}

/* A slot word stored and loaded, then a FILLW and a MOVEW into the slot window, each one exit. */
static int32_t check_slot(void)
{
    volatile uint32_t *slot = (volatile uint32_t *)PTEST_GFX_SLOT;
    uint32_t i;

    *slot = 0x5EED1234u;
    if (*slot != 0x5EED1234u) {
        return 93;
    }
    if (__builtin_fillw(slot, 0x0F0F0F0Fu, BLOCK_WORDS) != 0) {
        return 93;
    }
    for (i = 0; i < BLOCK_WORDS; i++) {
        upload_words[i] = 0xC0DE0000u + i;
        if (slot[i] != 0x0F0F0F0Fu) {
            return 93;
        }
    }
    if (__builtin_movew(slot + BLOCK_WORDS, upload_words, BLOCK_WORDS) != 0) {
        return 93;
    }
    for (i = 0; i < BLOCK_WORDS; i++) {
        if (slot[BLOCK_WORDS + i] != 0xC0DE0000u + i) {
            return 93;
        }
    }
    return __builtin_fillw(slot, 0, 2u * BLOCK_WORDS) == 0 ? 0 : 93;
}

/* Waits until the open upload has drained: 0, or 96 when it has not after SETTLE_FRAMES. */
static int32_t drained(void)
{
    uint32_t frames = 0;

    while (CONS32_GFX2_UPLOAD_STATE(*CONS32_GFX2_UPLOAD_STATUS) != CONS32_GFX2_UPLOAD_IDLE) {
        if (++frames > SETTLE_FRAMES) {
            return 96;
        }
        WaitFrame();
    }
    return *CONS32_GFX2_UPLOAD_REMAINING == 0 ? 0 : 96;
}

/* The fast path may stop at a busy OPEN, but it must never skip
 * a rejected row or issue writes after an invalid descriptor. */
static int32_t check_rows(uint32_t dst)
{
    uint32_t epoch = GraphicsEpoch();
    uint32_t desc[4] = {dst, 4u, GFX_PUSH_ROWS, 128u};
    uint32_t source = (uint32_t)upload_words;
    uint32_t rows = (uint32_t)desc;
    uint32_t stamp = *CONS32_GFX2_FRAME_COMMIT;

    if (DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_POLL, stamp, epoch, 0) ||
        !DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_POLL, stamp, epoch + 1u, 0) ||
        DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PUSH, source, rows, epoch + 1u) ||
        DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PUSH, source, 0, epoch) ||
        DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PUSH, source + 1u, rows, epoch) ||
        DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PUSH, 0, rows, epoch)) {
        return 95;
    }
    desc[2]++;
    if (DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PUSH, source, rows, epoch)) {
        return 95;
    }
    desc[2]--;
    desc[0] = *CONS32_GFX2_VRAM_SIZE - 4u;
    if (DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PUSH, source, rows, epoch)) {
        return 95;
    }
    desc[0] = dst;
    int32_t sent = DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PUSH, source, rows, epoch);
    return sent > 0 && sent <= (int32_t)GFX_PUSH_ROWS ? drained() : 95;
}

/* Two uploads: through the UPLOAD request, then by a MOVEW into the window as libg2 pushes. */
static int32_t check_upload(void)
{
    uint32_t vram = *CONS32_GFX2_VRAM_SIZE;
    uint32_t pair[2];
    uint32_t i;

    if (vram < 2u * VRAM_TAIL) {
        return 94;
    }
    for (i = 0; i < UPLOAD_WORDS; i++) {
        upload_words[i] = i * 0x01010101u ^ 0xA5u;
    }
    if (GraphicsUploadOpen(vram - VRAM_TAIL, UPLOAD_WORDS * 4u) != 0 ||
        DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_UPLOAD, (uint32_t)upload_words, UPLOAD_WORDS, 0) !=
            (int32_t)UPLOAD_WORDS) {
        return 95;
    }
    if (drained() != 0) {
        return 96;
    }
    if (GraphicsUploadOpen(vram - VRAM_TAIL, UPLOAD_WORDS * 4u) != 0 ||
        __builtin_movew(CONS32_GFX2_UPLOAD_WINDOW, upload_words, UPLOAD_WORDS) != 0) {
        return 98;
    }
    if (drained() != 0) {
        return 99;
    }
    if (check_rows(vram - VRAM_TAIL)) {
        return 95;
    }
    pair[0] = pair[1] = 0xFFFFFFFFu;
    if (DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_RESULT, (uint32_t)pair, 0, 0) != 0 ||
        pair[1] != *CONS32_GFX2_COMMIT_SEQ) {
        return 97;
    }
    return 0;
}

/* Bad tails and stale epochs must not write a valid first word. */
static int32_t check_patch(void)
{
    volatile uint32_t *slot = (volatile uint32_t *)0xF0263000u;
    uint32_t pairs[] = {3072u, 37u, 4096u, 91u};
    uint32_t sprite[16] = {1u};
    uint32_t epoch = GraphicsEpoch();

    if (DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_SESSION, TaskId(), epoch, 1) ||
        !DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_SESSION, TaskId(), epoch + 1u, 1) ||
        !DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_FENCE, 0, 2, 0) ||
        DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_FENCE, *CONS32_GFX2_FRAME_COMMIT, 0, 0)) {
        return 98;
    }
    /* Even the graphics owner cannot use the V1 sprite aperture on V2. */
    if (DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_SPRITE, (uint32_t)sprite, 0, 0) != 0 ||
        DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_SPRITE, 0, 0, 0) != KERR_FAULT) {
        return 98;
    }
    *slot = 0;
    uint32_t seq = *CONS32_GFX2_COMMIT_SEQ;
    uint32_t src = (uint32_t)sprite;
    if (DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_BANK, src, (1u << 16) | 3072u, epoch - 1u) ||
        DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_BANK, src, (2u << 16) | 4095u, epoch) ||
        DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_BANK, src, (2u << 16) | 5119u, epoch) ||
        DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_BANK, src, (17u << 16) | 3072u, epoch) ||
        DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_RAW, 1u, epoch, 0xfffffffcu) ||
        DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_RAW, 0, epoch - 1u, src) ||
        *slot || *CONS32_GFX2_COMMIT_SEQ != seq || sprite[0] != 1u) {
        return 98;
    }
    if (DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PATCH, (uint32_t)pairs, 2, epoch) != KERR_INVALID ||
        !DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PATCH, (uint32_t)pairs, 1, epoch - 1u) || *slot) {
        return 98;
    }
    if (DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PATCH, (uint32_t)pairs, 1, epoch) || *slot != 37u) {
        return 98;
    }
    *slot = 0;
    return 0;
}

/* No COMMIT here. Check both gates, retention of a pending submission,
 * and a later owner-only frame after both stamps have started. */
static int32_t check_gates(void)
{
    volatile uint32_t *gate = CONS32_GFX2_SLOT(GFX2_SLOT_GATES);
    volatile uint32_t *frame = CONS32_GFX2_SLOT(GFX2_SLOT_FRAME);
    uint32_t seq = *CONS32_GFX2_COMMIT_SEQ;
    uint32_t old_size = 0x01E00280u, size = 0x00F00140u;

    gate[0] = 0;
    gate[2] = 0;
    uint32_t epoch = GraphicsEpoch();
    uint32_t reply[3] = {size, 1, 2};
    if (DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_SUBMIT, 0, epoch, 0xfffffffcu) ||
        DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_SUBMIT, 0, epoch + 1, (uint32_t)reply) ||
        DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_TAKE, seq, epoch + 1, GFX_TAKE_SCENE) ||
        *CONS32_GFX2_COMMIT_SEQ != seq || gate[0] || gate[2] ||
        reply[0] != size || reply[1] != 1 || reply[2] != 2) {
        return 99;
    }
    gate[GFX2_SCENE_AUTHOR] = TaskId();
    frame[GFX2_FRAME_FLAGS] = GFX2_FRAME_RASTER_VALID;
    frame[GFX2_FRAME_SCENE_SIZE] = old_size;
    if (DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_GATES, GFX2_PART_BOTH, 3, size) || gate[0] || gate[2]) {
        return 99;
    }
    gate[GFX2_SCENE_AUTHOR] = 0;
    if (DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_GATES, 3, 0, size) ||
        DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_GATES, GFX2_PART_SCENE, 2, size) ||
        DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_GATES, GFX2_PART_BOTH, 3, size) != 1 ||
        *CONS32_GFX2_COMMIT_SEQ != seq || gate[0] != 1 || gate[2] != 1 ||
        gate[1] != seq + 1u || gate[3] != seq + 1u || gate[GFX2_PREVIOUS_SIZE] != old_size ||
        frame[GFX2_FRAME_SCENE_SIZE] != size || frame[GFX2_FRAME_FLAGS] != 0x33u ||
        CONS32_GFX2_LIST[GFX2_OWNER_GATE] != GFX2_FENCE || CONS32_GFX2_LIST[GFX2_SCENE_GATE] != GFX2_FENCE) {
        return 99;
    }
    if (DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_GATES, GFX2_PART_OWNER, 0, 0) ||
        gate[3] != seq + 1u || !gate[2] || frame[GFX2_FRAME_FLAGS] != 0x33u) {
        return 99;
    }
    gate[1] = *CONS32_GFX2_FRAME_COMMIT;
    gate[3] = gate[1];
    if (DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_GATES, GFX2_PART_OWNER, 0, 0) != 1 ||
        !gate[0] || gate[2] || frame[GFX2_FRAME_FLAGS] != 3u ||
        CONS32_GFX2_LIST[GFX2_SCENE_GATE] != GFX2_JUMP(GFX2_LIST_END)) {
        return 99;
    }
    return 0;
}

int32_t ptest_graphics(const uint32_t *params)
{
    int32_t result = check_instructions();

    if (result != 0 || params[PTEST_GRAPHICS] == 0) {
        return result;
    }
    if (GraphicsLocks(1, NULL) != KERR_REFUSED ||
        DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_GATES, GFX2_PART_OWNER, 1, 0) || GraphicsAcquire() != 0 ||
        GraphicsLocks(0, NULL) != 0) {
        return 92;
    }
    result = check_patch();
    if (!result) {
        result = check_slot();
    }
    if (!result) {
        result = ptest_transfers();
    }
    if (result == 0) {
        result = check_upload();
    }
    if (!result) {
        result = check_gates();
    }
    if (result == 0) {
        cons32_puts("protected: graphics checked\n");
    }
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
