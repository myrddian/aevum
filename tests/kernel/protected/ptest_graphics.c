/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <cons32_gfx2.h>
#include <kernel.h>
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
    pair[0] = pair[1] = 0xFFFFFFFFu;
    if (DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_RESULT, (uint32_t)pair, 0, 0) != 0 ||
        pair[1] != *CONS32_GFX2_COMMIT_SEQ) {
        return 97;
    }
    return 0;
}

int32_t ptest_graphics(const uint32_t *params)
{
    int32_t result = check_instructions();

    if (result != 0 || params[PTEST_GRAPHICS] == 0) {
        return result;
    }
    if (GraphicsAcquire() != 0) {
        return 92;
    }
    result = check_slot();
    if (!result) {
        result = ptest_transfers();
    }
    if (result == 0) {
        result = check_upload();
    }
    if (result == 0) {
        cons32_puts("protected: graphics checked\n");
    }
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
