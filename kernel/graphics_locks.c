/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "graphics_locks.h"

#include "gfx_device.h"

#include <cons32_gfx2.h>
#include <string.h>

/* The page tracker's table (spec/abi/kernel-v15.md). One table serves every task,
 * so a set the kernel console, a lender, a lessee or any program committed through LIBGFX or
 * LIBG2 locks the pages for all of them. A set's mask is kept until the device's registers show
 * that the set can no longer be pending, active or awaiting presentation. An OPEN whose pages a
 * live set holds is not written: the caller sees result 4, OPEN_LOCKED, and takes its usual
 * wait. A COMMIT_SEQ the tracker did not record is a set committed around it, by a program that
 * writes registers itself. Only the full reference device can check those pages. */

#define LOCK_SETS 8u
#define OPEN_LOCKED 4u
#define REACHED(a, b) ((uint32_t)((a) - (b)) < 0x80000000u)

enum { PREDICT_FREE, PREDICT_LOCKED, PREDICT_UNKNOWN };
enum { HOLD_NONE, HOLD_FRAME, HOLD_ALL };

/* One look at the device: the commit state and stamps, read in the order the fences use. */
typedef struct {
    uint32_t seq, act, pub;
    bool pending, stopped;
} DeviceLook;

static struct {
    LockSet sets[LOCK_SETS];
    uint32_t count;
    uint32_t own;                  /* the stamp of the last COMMIT recorded, */
    uint32_t seen;                 /* and the last COMMIT_SEQ seen that was not recorded */
    uint32_t any[LOCK_MASK_WORDS]; /* the union of the held masks */
    uint32_t unknown;              /* the newest stamp whose mask is not held, */
    bool has_unknown;              /* while there is one */
    bool shadow;                   /* probes: write a predicted-locked OPEN anyway, to compare */
    uint32_t stats[CONS32_LOCKS_STATS];
} locks;

/* The commit state before FRAME_COMMIT and PUBLISHED_COMMIT, as the fences read them, so a start
 * or a publication between the reads is seen as happened. */
static void look(DeviceLook *d)
{
    uint32_t commit = CONS32_GFX2_COMMIT_STATE(*CONS32_GFX2_STATUS);

    d->seq = *CONS32_GFX2_COMMIT_SEQ;
    d->pending = commit == CONS32_GFX2_COMMIT_VALIDATING || commit == CONS32_GFX2_COMMIT_PENDING;
    d->act = *CONS32_GFX2_FRAME_COMMIT;
    d->pub = *CONS32_GFX2_PUBLISHED_COMMIT;
    d->stopped = (*CONS32_GFX2_CONTROL & CONS32_GFX2_STOP) != 0 &&
                 CONS32_GFX2_FRAME_STATE(*CONS32_GFX2_STATUS) == CONS32_GFX2_FRAME_IDLE;
}

/* What the set with this stamp may lock: its whole mask while it is pending, or active while the
 * machine is not stopped; its display pairs once it has started and is not yet published. */
static uint32_t hold(const DeviceLook *d, uint32_t stamp)
{
    if ((d->pending && d->seq == stamp) || (d->act == stamp && !d->stopped)) {
        return HOLD_ALL;
    }
    if (REACHED(d->act, stamp) && !REACHED(d->pub, stamp)) {
        return HOLD_FRAME;
    }
    return HOLD_NONE;
}

/* Whether the set can never hold a lock again: it left the slot without starting (a refusal or
 * a release), or a later set has started and its own result has been published. The newest
 * started set stays, since clearing STOP makes it active again. */
static bool retired(const DeviceLook *d, uint32_t stamp)
{
    if (d->pending && d->seq == stamp) {
        return false;
    }
    return !REACHED(d->act, stamp) || (d->act != stamp && REACHED(d->pub, stamp));
}

static void retire(const DeviceLook *d)
{
    uint32_t kept = 0;

    memset(locks.any, 0, sizeof(locks.any));
    for (uint32_t i = 0; i < locks.count; i++) {
        if (!retired(d, locks.sets[i].stamp)) {
            locks.sets[kept] = locks.sets[i];
            for (uint32_t w = 0; w < LOCK_MASK_WORDS; w++) {
                locks.any[w] |= locks.sets[kept].pages[w];
            }
            kept++;
        }
    }
    locks.count = kept;
    if (locks.has_unknown && retired(d, locks.unknown)) {
        locks.has_unknown = false;
    }
}

/* A stamp whose mask is not held: a set committed around the tracker, or one pushed out of a
 * full table. */
static void forget(uint32_t stamp)
{
    if (!locks.has_unknown || REACHED(stamp, locks.unknown)) {
        locks.unknown = stamp;
        locks.has_unknown = true;
    }
}

/* COMMIT through the tracker: the sets the device has finished with are retired, the working
 * set's mask is measured into the next free entry, COMMIT is written and the mask recorded under
 * the COMMIT_SEQ it returns. A full table pushes its oldest set out, which then counts as one
 * committed around the tracker. */
uint32_t graphics_locks_commit(void)
{
    DeviceLook d;

    look(&d);
    retire(&d);
    if (locks.count == LOCK_SETS) {
        forget(locks.sets[0].stamp);
        memmove(&locks.sets[0], &locks.sets[1], (LOCK_SETS - 1u) * sizeof(LockSet));
        locks.count--;
    }
    LockSet *set = &locks.sets[locks.count];
    graphics_locks_measure(set);
    for (uint32_t w = 0; w < LOCK_MASK_WORDS; w++) {
        locks.any[w] |= set->pages[w];
    }
    locks.count++;
    locks.stats[CONS32_LOCKS_COMMITS]++;
    /* Little follows COMMIT, so the caller's next OPEN can still meet the copy window. */
    *CONS32_GFX2_COMMIT = 1;
    set->stamp = *CONS32_GFX2_COMMIT_SEQ;
    locks.own = set->stamp;
    return set->stamp;
}

/* After a LOST nothing the device held is live. The COMMIT_SEQ it shows now is taken as seen,
 * so that a counter its reset changed is not a set committed around the tracker. */
void graphics_locks_empty(void)
{
    locks.count = 0;
    locks.has_unknown = false;
    memset(locks.any, 0, sizeof(locks.any));
    locks.own = *CONS32_GFX2_COMMIT_SEQ;
    locks.seen = locks.own;
}

void graphics_locks_count_lost(void)
{
    locks.stats[CONS32_LOCKS_LOSTS]++;
}

/* Whether a page of the range is in what a set holds now. */
static bool held(uint32_t vram, uint32_t bytes, const DeviceLook *d)
{
    for (uint32_t i = 0; i < locks.count; i++) {
        const LockSet *set = &locks.sets[i];
        uint32_t holds = hold(d, set->stamp);
        if (holds != HOLD_NONE &&
            graphics_locks_touch(holds == HOLD_ALL ? set->pages : set->frame, vram, bytes)) {
            return true;
        }
    }
    return false;
}

/* The device's own tests 1 to 3 come first: only an OPEN that would reach test 4 is predicted.
 * Busy is looked at before anything else, so an OPEN in a commit's copy window is written soon
 * after the COMMIT and refused there, as the device's own order has it. */
static bool device_busy(void)
{
    uint32_t state = CONS32_GFX2_UPLOAD_STATE(*CONS32_GFX2_UPLOAD_STATUS);
    uint32_t commit = CONS32_GFX2_COMMIT_STATE(*CONS32_GFX2_STATUS);

    return state != CONS32_GFX2_UPLOAD_IDLE || commit == CONS32_GFX2_COMMIT_VALIDATING;
}

static bool range_valid(uint32_t vram, uint32_t bytes)
{
    uint32_t size = *CONS32_GFX2_VRAM_SIZE;

    return ((vram | bytes) & 3u) == 0 && bytes != 0 && bytes <= size && vram <= size - bytes;
}

static uint32_t predict(uint32_t vram, uint32_t bytes)
{
    uint32_t seq = *CONS32_GFX2_COMMIT_SEQ;
    DeviceLook d;

    /* On compact, draining can finish between this read and OPEN. Always check
     * the mask there, even when the device would currently refuse the request. */
    if (!machine_compact && device_busy()) {
        return PREDICT_FREE;
    }
    if (seq != locks.own && seq != locks.seen) {
        locks.seen = seq;
        forget(seq);
    }
    if (!locks.has_unknown && !graphics_locks_touch(locks.any, vram, bytes)) {
        return PREDICT_FREE;
    }
    look(&d);
    retire(&d);
    if (locks.has_unknown && hold(&d, locks.unknown) != HOLD_NONE && range_valid(vram, bytes)) {
        return PREDICT_UNKNOWN;
    }
    if (!held(vram, bytes, &d) || !range_valid(vram, bytes)) {
        return PREDICT_FREE;
    }
    return PREDICT_LOCKED;
}

static void count(uint32_t predicted, uint32_t result)
{
    uint32_t *stats = locks.stats;

    if (predicted == PREDICT_UNKNOWN) {
        stats[CONS32_LOCKS_UNKNOWN]++;
    } else if (predicted == PREDICT_FREE && result == OPEN_LOCKED) {
        stats[CONS32_LOCKS_MISSED]++;
    } else if (predicted == PREDICT_LOCKED && result == OPEN_LOCKED) {
        stats[CONS32_LOCKS_CONFIRMED]++;
    } else if (predicted == PREDICT_LOCKED && result == 0) {
        stats[CONS32_LOCKS_FALSE_BLOCKS]++;
    }
}

/* Kernel v15. 0 on a V1 machine, where nothing is written. */
uint32_t GraphicsCommit(void)
{
    return gfx_device_v2 ? graphics_locks_commit() : 0;
}

/* Kernel v15: one OPEN of [vram, vram + bytes). Returns the device's result, or 4 with no OPEN
 * for a range a live set holds. 3, a bad range, on a V1 machine. */
uint32_t GraphicsUploadOpen(uint32_t vram, uint32_t bytes)
{
    if (!gfx_device_v2) {
        return 3u;
    }
    uint32_t predicted = predict(vram, bytes);

    locks.stats[CONS32_LOCKS_CHECKS]++;
    if (machine_compact && predicted == PREDICT_UNKNOWN) {
        locks.stats[CONS32_LOCKS_UNKNOWN]++;
        locks.stats[CONS32_LOCKS_SKIPPED]++;
        return OPEN_LOCKED;
    }
    if (predicted == PREDICT_LOCKED && !locks.shadow) {
        locks.stats[CONS32_LOCKS_SKIPPED]++;
        return OPEN_LOCKED;
    }
    *CONS32_GFX2_UPLOAD_DEST = vram;
    *CONS32_GFX2_UPLOAD_LENGTH = bytes;
    *CONS32_GFX2_UPLOAD_CONTROL = CONS32_GFX2_UPLOAD_OPEN;
    uint32_t result = CONS32_GFX2_UPLOAD_RESULT(*CONS32_GFX2_UPLOAD_STATUS);
    count(predicted, result);
    return result;
}

/* Kernel v15, for probes. stats may be NULL. */
int32_t GraphicsLocks(uint32_t shadow, uint32_t *stats)
{
    if (shadow && machine_compact) {
        return KERR_REFUSED;
    }
    locks.shadow = shadow != 0;
    if (stats != NULL) {
        memcpy(stats, locks.stats, sizeof(locks.stats));
    }
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
