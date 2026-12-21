/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "driver_request.h"
#include "machine_profile.h"
#include "gfx_device.h"
#include <gfx_working_set.h>
#include "seq_internal.h"

#include <cons32_gfx2.h>
#include <cons32_device.h>
#include <cons32_copper_blitter.h>

/* Graphics driver requests (ADR 0076, driver 1). Each operation checks
 * the device and claim it needs before accessing the hardware. */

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

/* One snapshot of task, claim and epoch. The driver still verifies
 * ownership on every individual write. The user cannot mask IRQs. */
static int32_t session(uint32_t task, uint32_t epoch, uint32_t check_epoch)
{
    if (task != (uint32_t)TaskId()) {
        return CONS32_DEVICE_INVALID;
    }
    if (!owner()) {
        return CONS32_DEVICE_CONFLICT;
    }
    if ((check_epoch & 1u) && epoch != GraphicsEpoch()) {
        return CONS32_DEVICE_LOST;
    }
    if ((check_epoch & 2u) && (!(*CONS32_GFX2_CONTROL & CONS32_GFX2_ONCE) ||
                               *CONS32_VIDEO_RASTER != ((check_epoch >> 2) & 1u) ||
                               *CONS32_MODE != (check_epoch >> 8))) {
        return CONS32_DEVICE_CONFLICT;
    }
    if (check_epoch & GFX_SESSION_SLOT) {
        uint32_t commit = CONS32_GFX2_COMMIT_STATE(*CONS32_GFX2_STATUS);
        if (commit == CONS32_GFX2_COMMIT_VALIDATING || commit == CONS32_GFX2_COMMIT_PENDING) {
            return CONS32_DEVICE_BUSY;
        }
    }
    return CONS32_DEVICE_OK;
}

/* A sparse run in the transfer bank. Validate the entire span before
 * writing. Recheck the claim and epoch after staging, with IRQs off. */
static int32_t patch(uint32_t src, uint32_t count, uint32_t epoch)
{
    uint32_t pairs[2u * GFX_PATCH_MAX];
    if (!count || count > GFX_PATCH_MAX) {
        return KERR_INVALID;
    }
    if (driver_caller.copy_in(pairs, src, count * 8u)) {
        return KERR_FAULT;
    }
    return gfx_apply_patch(pairs, count, epoch);
}

/* Both entries provide a private copy. DMA cannot change an offset
 * between the range check and the write. */
int32_t gfx_apply_patch(const uint32_t *pairs, uint32_t count, uint32_t epoch)
{
    volatile uint32_t *base = CONS32_GFX2_SLOT(0);
    uint32_t enabled;
    int32_t result;

    for (uint32_t i = 0; i < count; i++) {
        uint32_t word = pairs[2u * i];

        if (word < 32u * CONS32_GFX2_SLOT_WORDS || word >= 255u * CONS32_GFX2_SLOT_WORDS) {
            return KERR_INVALID;
        }
    }
    enabled = __builtin_rdctx(7);
    __builtin_di();
    result = session(TaskId(), epoch, 1);
    if (!result && SceneLessee()) {
        result = CONS32_DEVICE_BUSY;
    }
    if (!result) {
        for (uint32_t i = 0; i < count; i++) {
            base[pairs[2u * i]] = pairs[2u * i + 1u];
        }
    }
    if (enabled) {
        __builtin_ei();
    }
    return result;
}

/* Legacy clients check a binding before each run. Read both flip
 * counts around the sampled routing state as the library does. */
static int32_t route_current(uint32_t expected, uint32_t mode, uint32_t binding)
{
    uint32_t raster = mode & 1u;
    uint32_t route = binding & 3u;
    uint32_t front = 1u << (4u + raster);
    uint32_t mask = 3u | front | CONS32_BUFFER_PENDING(route);
    uint32_t status = route | ((binding & 256u) ? front : 0);
    const volatile uint32_t *flips = raster ? CONS32_RASTER_FLIPS_1024 : CONS32_RASTER_FLIPS_640;

    bool scene = (binding & 16u) != 0;
    if (scene && SceneLessee()) {
        return -1;
    }
    bool valid = !gfx_device_v2 && graphics_owned(sched_current()) && *flips == expected &&
           (*CONS32_RASTER_BUFFER_STATUS & mask) == status && *CONS32_VIDEO_RASTER == raster &&
           *CONS32_MODE == (mode >> 8) && *CONS32_RASTER_BUFFER_CONTROL == route && *flips == expected;
    if (valid && (binding & 48u) && (*CONS32_BLIT_STATUS & CONS32_BLIT_BUSY)) {
        return 2;
    }
    if (valid && scene && (*CONS32_VIDEO_STATUS & 3u)) {
        return 2;
    }
    return valid;
}

/* A single column is not contiguous in the map. Stage it once, then
 * check the epoch and claim again every eight writes. */
static int32_t column(uint32_t pos, uint32_t src, uint32_t epoch, uint32_t op)
{
    uint32_t x = pos & 255u, y = (pos >> 8) & 255u, rows = (pos >> 16) & 255u;
    uint32_t width = 1u + (pos >> 24);
    uint32_t cells[96];

    if (machine_compact || x + width > 128u || y >= 96u || !rows || rows > 96u - y ||
        (width > 1u && op != GFX_REQUEST_GLYPH_PAINT)) {
        return CONS32_DEVICE_INVALID;
    }
    if (op == GFX_REQUEST_GLYPH_COLUMN && driver_caller.copy_in(cells, src, rows * 4u)) {
        return CONS32_DEVICE_FAULT_UNAVAILABLE;
    }
    for (uint32_t i = 0; i < rows;) {
        kernel_lock();
        int32_t status = session(TaskId(), epoch, 1);
        if (status) {
            kernel_unlock();
            return status;
        }
        uint32_t words = 0;
        for (uint32_t n = 0; n < 8u && i < rows && words + width <= 256; n++, i++) {
            words += width;
            uint32_t index = (y + i) * 128u + x;
            if (op == GFX_REQUEST_GLYPH_READ) {
                cells[i] = CONS32_GLYPH_MAP[index];
            } else if (width > 1u) {
                if (__builtin_fillw(CONS32_GLYPH_MAP + index, src, width)) {
                    kernel_unlock();
                    return CONS32_DEVICE_REFUSED;
                }
            } else {
                CONS32_GLYPH_MAP[index] = op == GFX_REQUEST_GLYPH_PAINT ? src : cells[i];
            }
        }
        kernel_unlock();
    }
    if (op == GFX_REQUEST_GLYPH_READ && driver_caller.copy_out(src, cells, rows * 4u)) {
        return CONS32_DEVICE_FAULT_UNAVAILABLE;
    }
    return CONS32_DEVICE_OK;
}

static int32_t capture(uint32_t pos, uint32_t dst, uint32_t epoch)
{
    return column(pos, dst, epoch, GFX_REQUEST_GLYPH_READ);
}

static int32_t restore(uint32_t pos, uint32_t src, uint32_t epoch)
{
    return column(pos, src, epoch, GFX_REQUEST_GLYPH_COLUMN);
}

static int32_t paint(uint32_t pos, uint32_t value, uint32_t epoch)
{
    return column(pos, value, epoch, GFX_REQUEST_GLYPH_PAINT);
}

/* A pane can choose contrasting ink without gaining the right to
 * change the desktop palette or read any of the owner's registers. */
static int32_t desktop_rgb(uint32_t index, uint32_t b, uint32_t c)
{
    if (index >= 16u || b || c) {
        return KERR_INVALID;
    }
    return CONS32_PALETTE[index] & 0xffffffu;
}

/* Sample the commit before the start, just like a direct fence poll.
 * Only a current graphics owner may inspect this state. */
static int32_t fence(uint32_t stamp, uint32_t published, uint32_t reserved)
{
    if (!owner() || reserved || published > 1u) {
        return CONS32_DEVICE_CONFLICT;
    }
    uint32_t status = *CONS32_GFX2_STATUS;
    uint32_t commit = CONS32_GFX2_COMMIT_STATE(status);
    uint32_t start = *CONS32_GFX2_FRAME_COMMIT;

    if (start - stamp >= 0x80000000u) {
        bool live = commit == CONS32_GFX2_COMMIT_VALIDATING || commit == CONS32_GFX2_COMMIT_PENDING;
        return live ? CONS32_DEVICE_PENDING : CONS32_DEVICE_CONFLICT;
    }
    if (!published || *CONS32_GFX2_PUBLISHED_COMMIT - stamp < 0x80000000u) {
        return CONS32_DEVICE_OK;
    }
    bool bad = (status & CONS32_GFX2_INLINE_CP) && (status & CONS32_GFX2_LIST_ERROR) &&
               *CONS32_GFX2_FRAME_COMMIT == stamp;
    return bad ? CONS32_DEVICE_INVALID : CONS32_DEVICE_PENDING;
}

/* A V1 sprite changes as a unit. Require the same route, renderer and
 * lease checks as a standalone scene guard, through the last word. */
int32_t gfx_apply_sprite(const uint32_t *words, uint32_t flips, uint32_t binding)
{
    uint32_t enabled = __builtin_rdctx(7);
    uint32_t mode = ((binding >> 16) & 1u) | ((binding >> 16) & 0xff00u);
    uint32_t slot = (binding >> 9) & 127u;
    __builtin_di();
    int32_t result = route_current(flips, mode, (binding & 0x103u) | 16u);
    if (result == 1 && __builtin_movew(CONS32_SPRITE(slot), words, 16)) {
        result = -1;
    }
    if (enabled) {
        __builtin_ei();
    }
    return result;
}

static int32_t sprite(uint32_t src, uint32_t flips, uint32_t binding)
{
    uint32_t words[16];

    if (driver_caller.copy_in(words, src, sizeof words)) {
        return KERR_FAULT;
    }
    return gfx_apply_sprite(words, flips, binding);
}

/* One owner/epoch snapshot and fence read. LIBGFX also needs the
 * current display binding. LIBG2 needs the original LOST result. */
static int32_t poll_frame(uint32_t stamp, uint32_t epoch, uint32_t flags)
{
    uint32_t check = flags & GFX_POLL_ROUTE ? (flags & ~15u) | (flags & 4u) | 3u : 1u;
    int32_t status = session(TaskId(), epoch, check);

    if (status) {
        return (flags & GFX_POLL_ROUTE) ? CONS32_DEVICE_CONFLICT : status;
    }
    status = fence(stamp, flags & GFX_POLL_PUBLISHED, 0);
    if (!status && (flags & GFX_POLL_SLOT)) {
        uint32_t commit = CONS32_GFX2_COMMIT_STATE(*CONS32_GFX2_STATUS);
        if (commit == CONS32_GFX2_COMMIT_VALIDATING || commit == CONS32_GFX2_COMMIT_PENDING) {
            return CONS32_DEVICE_PENDING;
        }
    }
    return status;
}

/* Only the protected exit vector can prove residency without a copy.
 * Other callers use their ordinary guarded OPEN and MOVEW path. */
static int32_t decline_push(uint32_t src, uint32_t descriptor, uint32_t epoch)
{
    (void)src;
    (void)descriptor;
    (void)epoch;
    return 0;
}

/* A single owner can reuse its working set after STARTED (or PUBLISHED
 * for legacy scene submission). A lease, previous writer, busy slot or
 * lost binding declines before any write. The caller then waits normally. */
int32_t gfx_take_part(uint32_t stamp, uint32_t epoch, uint32_t flags)
{
    volatile uint32_t *record = CONS32_GFX2_SLOT(GFX2_SLOT_GATES);
    uint32_t check = (flags & ~3u) | 3u | GFX_SESSION_SLOT;
    if (session(TaskId(), epoch, check) || SceneLessee() || record[GFX2_SCENE_WRITER] ||
        record[GFX2_SCENE_AUTHOR] || !GFX2_REACHED(*CONS32_GFX2_FRAME_COMMIT, stamp) ||
        ((flags & GFX_TAKE_PUBLISHED) && !GFX2_REACHED(*CONS32_GFX2_PUBLISHED_COMMIT, stamp))) {
        return 0;
    }
    if (flags & GFX_TAKE_SCENE) {
        uint32_t frame = CONS32_GFX2_SLOT(GFX2_SLOT_FRAME)[GFX2_FRAME_FLAGS];
        if ((record[2] || (frame & GFX2_FRAME_FLIP_SCENE)) &&
            !GFX2_REACHED(*CONS32_GFX2_FRAME_COMMIT, record[3])) {
            return 0;
        }
        CONS32_GFX2_LIST[GFX2_SCENE_GATE] = GFX2_JUMP(GFX2_LIST_END);
        CONS32_GFX2_SLOT(GFX2_SLOT_FRAME)[GFX2_FRAME_FLAGS] &= ~GFX2_FRAME_FLIP_SCENE;
        record[2] = 0;
    } else {
        /* These three slot numbers are the scene's VRAM staging surfaces. */
        for (uint32_t i = 17; i <= 19; i++) {
            if (CONS32_GFX2_SLOT(i)[3] & 0x80000000u) {
                CONS32_GFX2_SLOT(i)[3] = 0;
            }
        }
    }
    return 1;
}

/* Release a pending owner commit on the same binding. The library
 * handles refusal and lease cleanup on its ordinary path. */
int32_t gfx_settle(uint32_t seq, uint32_t epoch, uint32_t flags)
{
    if (session(TaskId(), epoch, flags | 3u) || SceneLessee() || *CONS32_GFX2_COMMIT_SEQ != seq) {
        return 0;
    }
    uint32_t state = CONS32_GFX2_COMMIT_STATE(*CONS32_GFX2_STATUS);
    if (state == CONS32_GFX2_COMMIT_VALIDATING) {
        return 2;
    }
    if (state == CONS32_GFX2_COMMIT_REFUSED) {
        return 0;
    }
    if (state == CONS32_GFX2_COMMIT_PENDING) {
        *CONS32_GFX2_CONTROL = CONS32_GFX2_ONCE;
    }
    return 1;
}

static const DriverOp ops[] = {
    &probe,
    &upload,
    &result,
    &gfx_download,
    &session,
    &patch,
    &route_current,
    &restore,
    &paint,
    &capture,
    &desktop_rgb,
    &fence,
    &sprite,
    &gfx_prepare_gates,
    &decline_push,
    &poll_frame,
};

const DriverTable gfx_requests = { ops, sizeof ops / sizeof ops[0] };

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
