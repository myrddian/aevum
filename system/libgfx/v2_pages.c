/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"

#include <cons32_gfx2.h>
#include <string.h>

/* The upload locks, kept by the library (prototype). Each COMMIT this library issues records the
 * reference mask of its set (spec/devices/mmio-v14-upload.md#vram-pages-and-reference-masks): the
 * pages of every valid display pair of slot 0, and the extent of every valid roleless surface in
 * slots 1 to 31 with VRAM space or MANAGED set, read back from the descriptor bank before the
 * COMMIT. A set's mask is kept until the device's registers show that the set can no longer be
 * pending, active or awaiting presentation. An OPEN whose pages a live set holds is not issued:
 * the caller sees result 4, OPEN_LOCKED, and takes its usual wait. The device still tests every
 * OPEN it receives, and a refusal with 4 that the library did not predict is counted. */

#define PAGE_SHIFT 16u
#define MASK_WORDS 8u /* 256 pages of 64 KiB, the 16 MiB of the minimum VRAM_SIZE */
#define PAGE_SETS 8u
#define SURFACE_SLOTS 32u
#define RASTER_PAGE_BYTES 786432u
#define SCENE_PAGE_BYTES 307200u
#define WORD3_VALID 0x80000000u
#define WORD3_MANAGED 0x200u
#define SPACE_VRAM 0u
#define OPEN_LOCKED 4u

enum { PREDICT_FREE, PREDICT_LOCKED, PREDICT_UNKNOWN };
enum { HOLD_NONE, HOLD_FRAME, HOLD_ALL };

/* A set's reference mask, and the part of it that its saved result keeps while it awaits
 * presentation: the pages of its valid display pairs. */
typedef struct {
    uint32_t stamp;
    uint32_t pages[MASK_WORDS];
    uint32_t frame[MASK_WORDS];
} PageSet;

/* One look at the device: the commit state and stamps, read in the order the fences use. */
typedef struct {
    uint32_t seq, act, pub;
    bool pending, stopped;
} DeviceLook;

static struct {
    PageSet sets[PAGE_SETS];
    uint32_t count;
    uint32_t own; /* the stamp of this library's last COMMIT, */
    uint32_t seen; /* and the last COMMIT_SEQ seen that was not this library's */
    uint32_t any[MASK_WORDS]; /* the union of the held masks */
    uint32_t unknown; /* the newest stamp whose mask the library does not hold, */
    bool has_unknown; /* while there is one */
    bool shadow; /* probes: issue a predicted-locked OPEN anyway, to compare */
    uint32_t last; /* the result of the last OPEN, issued or predicted */
    uint32_t stats[GFX2_PAGE_STATS];
} pages;

/* Pages first to last, inclusive, folded onto the mask's 256 pages, which stays conservative
 * above 16 MiB. */
static void mark(uint32_t *mask, uint32_t first, uint32_t bytes)
{
    uint32_t page = first >> PAGE_SHIFT;
    uint32_t last = (first + (bytes - 1u)) >> PAGE_SHIFT;

    if (bytes == 0) {
        return;
    }
    if (last < page || last - page >= MASK_WORDS * 32u) {
        memset(mask, 0xff, MASK_WORDS * 4u);
        return;
    }
    for (; page <= last; page++) {
        uint32_t bit = page & (MASK_WORDS * 32u - 1u);
        mask[bit >> 5] |= 1u << (bit & 31u);
    }
}

/* Bytes of a surface's extent clipped to VRAM: (height - 1) x stride + row bytes from BASE, with
 * the formats' bits per pixel as the model's conservative table gives them. */
static uint32_t surface_bytes(uint32_t base, uint32_t size, uint32_t stride, uint32_t format,
                              uint32_t vram)
{
    static const uint8_t bpp[8] = {1, 8, 4, 8, 8, 8, 8, 8};
    uint32_t width = size & 0xffffu;
    uint32_t height = size >> 16;
    uint32_t room = vram - base;
    uint32_t row = (width * bpp[format & 7u] + 7u) / 8u;

    if (width == 0 || height == 0) {
        return 0;
    }
    if (height > 1u && stride > (room - 1u) / (height - 1u)) {
        return room;
    }
    uint32_t extent = (height - 1u) * stride;
    return row > room - extent ? room : extent + row;
}

static void mark_surfaces(uint32_t *mask, uint32_t vram)
{
    for (uint32_t slot = 1; slot < SURFACE_SLOTS; slot++) {
        volatile uint32_t *words = CONS32_GFX2_SLOT(slot);
        uint32_t word3 = words[3];
        bool vram_space = ((word3 >> 4) & 7u) == SPACE_VRAM || (word3 & WORD3_MANAGED) != 0;
        if (!(word3 & WORD3_VALID) || !vram_space || ((word3 >> 12) & 7u) != 0) {
            continue;
        }
        uint32_t base = words[0];
        if (base < vram) {
            mark(mask, base, surface_bytes(base, words[1], words[2], word3, vram));
        }
    }
}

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
    if (GFX2_REACHED(d->act, stamp) && !GFX2_REACHED(d->pub, stamp)) {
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
    return !GFX2_REACHED(d->act, stamp) || (d->act != stamp && GFX2_REACHED(d->pub, stamp));
}

static void retire(const DeviceLook *d)
{
    uint32_t kept = 0;

    memset(pages.any, 0, sizeof(pages.any));
    for (uint32_t i = 0; i < pages.count; i++) {
        if (!retired(d, pages.sets[i].stamp)) {
            pages.sets[kept] = pages.sets[i];
            for (uint32_t w = 0; w < MASK_WORDS; w++) {
                pages.any[w] |= pages.sets[kept].pages[w];
            }
            kept++;
        }
    }
    pages.count = kept;
    if (pages.has_unknown && retired(d, pages.unknown)) {
        pages.has_unknown = false;
    }
}

/* A stamp whose mask is not held: another task's commit, or a set pushed out of a full table. */
static void forget(uint32_t stamp)
{
    if (!pages.has_unknown || GFX2_REACHED(stamp, pages.unknown)) {
        pages.unknown = stamp;
        pages.has_unknown = true;
    }
}

/* The reference mask of the working bank as it stands, into the next free entry, after the sets
 * the device has finished with are retired. Call it in the commit span, after the last descriptor
 * write and before COMMIT, so that the bank reads without the copy window's extra wait edge and
 * little is left to do after COMMIT. */
void gfx2_pages_measure(void)
{
    volatile uint32_t *frame = CONS32_GFX2_SLOT(GFX2_SLOT_FRAME);
    uint32_t flags = frame[GFX2_FRAME_FLAGS];
    DeviceLook d;

    look(&d);
    retire(&d);
    if (pages.count == PAGE_SETS) {
        forget(pages.sets[0].stamp);
        memmove(&pages.sets[0], &pages.sets[1], (PAGE_SETS - 1u) * sizeof(PageSet));
        pages.count--;
    }
    PageSet *set = &pages.sets[pages.count];
    uint32_t *mask = set->pages;
    memset(set->frame, 0, MASK_WORDS * 4u);
    if (flags & GFX2_FRAME_RASTER_VALID) {
        mark(set->frame, frame[0], RASTER_PAGE_BYTES);
        mark(set->frame, frame[1], RASTER_PAGE_BYTES);
    }
    if (flags & GFX2_FRAME_SCENE_VALID) {
        mark(set->frame, frame[2], SCENE_PAGE_BYTES);
        mark(set->frame, frame[3], SCENE_PAGE_BYTES);
    }
    memcpy(mask, set->frame, MASK_WORDS * 4u);
    mark_surfaces(mask, *CONS32_GFX2_VRAM_SIZE);
    for (uint32_t w = 0; w < MASK_WORDS; w++) {
        pages.any[w] |= mask[w];
    }
}

/* Record the measured mask under the stamp of the COMMIT just written. */
void gfx2_pages_note(uint32_t stamp)
{
    pages.own = stamp;
    pages.sets[pages.count].stamp = stamp;
    pages.count++;
    pages.stats[GFX2_PAGES_COMMITS]++;
}

/* Whether the mask has a page of the range. An upload chunk spans one page, at most two. */
static bool touches(const uint32_t *mask, uint32_t vram, uint32_t bytes)
{
    uint32_t page = vram >> PAGE_SHIFT;
    uint32_t last = (vram + (bytes - 1u)) >> PAGE_SHIFT;

    if (last < page || last - page >= MASK_WORDS * 32u) {
        return true;
    }
    for (; page <= last; page++) {
        uint32_t bit = page & (MASK_WORDS * 32u - 1u);
        if (mask[bit >> 5] & (1u << (bit & 31u))) {
            return true;
        }
    }
    return false;
}

/* Whether a page of the range is in what a set holds now. */
static bool held(uint32_t vram, uint32_t bytes, const DeviceLook *d)
{
    for (uint32_t i = 0; i < pages.count; i++) {
        const PageSet *set = &pages.sets[i];
        uint32_t holds = hold(d, set->stamp);
        if (holds != HOLD_NONE &&
            touches(holds == HOLD_ALL ? set->pages : set->frame, vram, bytes)) {
            return true;
        }
    }
    return false;
}

/* The device's own tests 1 to 3 come first: only an OPEN that would reach test 4 is predicted. */
static bool reaches_lock_test(uint32_t vram, uint32_t bytes)
{
    uint32_t size = *CONS32_GFX2_VRAM_SIZE;
    uint32_t state = CONS32_GFX2_UPLOAD_STATE(*CONS32_GFX2_UPLOAD_STATUS);
    uint32_t commit = CONS32_GFX2_COMMIT_STATE(*CONS32_GFX2_STATUS);

    if (state != CONS32_GFX2_UPLOAD_IDLE || commit == CONS32_GFX2_COMMIT_VALIDATING) {
        return false;
    }
    return ((vram | bytes) & 3u) == 0 && bytes != 0 && bytes <= size && vram <= size - bytes;
}

static uint32_t predict(uint32_t vram, uint32_t bytes)
{
    uint32_t seq = *CONS32_GFX2_COMMIT_SEQ;
    DeviceLook d;

    if (seq != pages.own && seq != pages.seen) {
        pages.seen = seq;
        forget(seq);
    }
    if (!pages.has_unknown && !touches(pages.any, vram, bytes)) {
        return PREDICT_FREE;
    }
    look(&d);
    retire(&d);
    if (pages.has_unknown && hold(&d, pages.unknown) != HOLD_NONE) {
        return PREDICT_UNKNOWN;
    }
    if (!held(vram, bytes, &d) || !reaches_lock_test(vram, bytes)) {
        return PREDICT_FREE;
    }
    return PREDICT_LOCKED;
}

static void count(uint32_t predicted, uint32_t result)
{
    uint32_t *stats = pages.stats;

    if (predicted == PREDICT_UNKNOWN) {
        stats[GFX2_PAGES_UNKNOWN]++;
    } else if (predicted == PREDICT_FREE && result == OPEN_LOCKED) {
        stats[GFX2_PAGES_MISSED]++;
    } else if (predicted == PREDICT_LOCKED && result == OPEN_LOCKED) {
        stats[GFX2_PAGES_CONFIRMED]++;
    } else if (predicted == PREDICT_LOCKED && result == 0) {
        stats[GFX2_PAGES_FALSE_BLOCKS]++;
    }
}

/* One OPEN of [vram, vram + bytes), with interrupts off. Returns the device's result, or 4 for a
 * range the library holds locked, with no OPEN written. */
uint32_t gfx2_upload_open(uint32_t vram, uint32_t bytes)
{
    uint32_t predicted = predict(vram, bytes);

    pages.stats[GFX2_PAGES_CHECKS]++;
    if (predicted == PREDICT_LOCKED && !pages.shadow) {
        pages.stats[GFX2_PAGES_SKIPPED]++;
        pages.last = OPEN_LOCKED;
        return pages.last;
    }
    *CONS32_GFX2_UPLOAD_DEST = vram;
    *CONS32_GFX2_UPLOAD_LENGTH = bytes;
    *CONS32_GFX2_UPLOAD_CONTROL = CONS32_GFX2_UPLOAD_OPEN;
    pages.last = CONS32_GFX2_UPLOAD_RESULT(*CONS32_GFX2_UPLOAD_STATUS);
    count(predicted, pages.last);
    return pages.last;
}

uint32_t gfx2_upload_result(void)
{
    return pages.last;
}

/* Probes only: copy the counters and set shadow mode, in which every OPEN reaches the device. */
void gfx2_pages_probe(uint32_t shadow, uint32_t *stats)
{
    pages.shadow = shadow != 0;
    memcpy(stats, pages.stats, sizeof(pages.stats));
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
