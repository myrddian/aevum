/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "driver_request.h"
#include "gfx_device.h"
#include "seq_internal.h"

#include <cons32_gfx2.h>

/* The graphics driver's requests (ADR 0076, driver 1): what a trapped access cannot carry. Each
 * but PROBE needs the Graphics V2 device and the caller's graphics claim. */

#define STAGE_WORDS (PAGE_SIZE / 4u)

/* The pool is the kernel's, so its runs are taken and given back under the lock. */
static uint32_t stage_take(void)
{
    uint32_t base;

    kernel_lock();
    base = PagesAlloc(1u);
    kernel_unlock();
    return base;
}

static void stage_free(uint32_t base)
{
    kernel_lock();
    PagesFree(base, 1u);
    kernel_unlock();
}

static bool owner(void)
{
    return gfx_device_v2 && graphics_owned(sched_current());
}

static int32_t probe(uint32_t a, uint32_t b, uint32_t c)
{
    (void)a;
    (void)b;
    (void)c;
    return driver_caller.is_protected() ? 1 : 0;
}

/* Pushes words from the caller's src into the open upload, a page at a time, and returns the
 * number pushed. A push the window refuses aborts the upload, as libg2's own push does. */
static int32_t upload(uint32_t src, uint32_t words, uint32_t c)
{
    uint32_t done = 0;
    uint32_t stage;

    (void)c;
    if (!owner()) {
        return KERR_REFUSED;
    }
    if (CONS32_GFX2_UPLOAD_STATE(*CONS32_GFX2_UPLOAD_STATUS) != CONS32_GFX2_UPLOAD_OPENED) {
        return KERR_INVALID;
    }
    stage = stage_take();
    if (stage == 0) {
        return KERR_NO_SPACE;
    }
    while (done < words) {
        uint32_t n = words - done < STAGE_WORDS ? words - done : STAGE_WORDS;

        if (driver_caller.copy_in((void *)stage, src + done * 4u, n * 4u) != 0) {
            stage_free(stage);
            return KERR_FAULT;
        }
        if (__builtin_movew((volatile uint32_t *)CONS32_GFX2_UPLOAD_WINDOW, (const uint32_t *)stage, n)) {
            *CONS32_GFX2_UPLOAD_CONTROL = CONS32_GFX2_UPLOAD_ABORT;
            stage_free(stage);
            return KERR_IO;
        }
        done += n;
    }
    stage_free(stage);
    return (int32_t)done;
}

/* Writes COMMIT_RESULT and then COMMIT_SEQ to the caller's out, read as one pair. */
static int32_t result(uint32_t out, uint32_t b, uint32_t c)
{
    uint32_t pair[2];
    uint32_t enabled;

    (void)b;
    (void)c;
    if (!owner()) {
        return KERR_REFUSED;
    }
    enabled = __builtin_rdctx(7);
    __builtin_di();
    pair[0] = *CONS32_GFX2_COMMIT_RESULT;
    pair[1] = *CONS32_GFX2_COMMIT_SEQ;
    if (enabled != 0) {
        __builtin_ei();
    }
    return driver_caller.copy_out(out, pair, sizeof pair) != 0 ? KERR_FAULT : 0;
}

static const DriverOp ops[] = {
    &probe,
    &upload,
    &result,
    NULL, /* DOWNLOAD: with the sequencer jobs of ADR 0075 */
};

const DriverTable gfx_requests = { ops, sizeof ops / sizeof ops[0] };

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
