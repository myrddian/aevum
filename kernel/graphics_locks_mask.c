/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "graphics_locks.h"

#include <cons32_gfx2.h>
#include <string.h>

/* A set's reference mask (spec/devices/mmio-v14-upload.md#vram-pages-and-reference-masks): the
 * pages of every valid display pair of slot 0, and the extent of every valid roleless surface in
 * slots 1 to 31 with VRAM space or MANAGED set, read back from the working bank before COMMIT,
 * where it reads without the copy window's extra wait edge. Pages past the mask's 256 fold onto
 * it, which stays conservative above 16 MiB. */

#define MASK_PAGES (LOCK_MASK_WORDS * 32u)
#define SURFACE_SLOTS 32u
#define RASTER_PAGE_BYTES 786432u
#define SCENE_PAGE_BYTES 307200u
#define FRAME_FLAGS 5u
#define FRAME_RASTER_VALID 0x01u
#define FRAME_SCENE_VALID 0x02u
#define WORD3_VALID 0x80000000u
#define WORD3_MANAGED 0x200u
#define SPACE_VRAM 0u

/* Pages first to first + bytes - 1, inclusive. */
static void mark(uint32_t *mask, uint32_t first, uint32_t bytes)
{
    uint32_t page = first >> LOCK_PAGE_SHIFT;
    uint32_t last = (first + (bytes - 1u)) >> LOCK_PAGE_SHIFT;

    if (bytes == 0) {
        return;
    }
    if (last < page || last - page >= MASK_PAGES) {
        memset(mask, 0xff, LOCK_MASK_WORDS * 4u);
        return;
    }
    /* Fill the covered bits of one mask word at a time. Fold only
     * the word index so a range may also cross the end of the mask. */
    while (page <= last) {
        uint32_t end = page | 31u;
        uint32_t top = end < last ? end : last;
        uint32_t bits = (0xffffffffu << (page & 31u)) & (0xffffffffu >> (31u - (top & 31u)));
        mask[(page >> 5) & (LOCK_MASK_WORDS - 1u)] |= bits;
        page = end + 1u;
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
        if (!(word3 & WORD3_VALID) || ((word3 >> 12) & 7u) != 0 ||
            (((word3 >> 4) & 7u) != SPACE_VRAM && !(word3 & WORD3_MANAGED))) {
            continue;
        }
        uint32_t base = words[0];
        if (base < vram) {
            mark(mask, base, surface_bytes(base, words[1], words[2], word3, vram));
        }
    }
}

/* The working set's masks as they stand, into set; its stamp is left to the caller. */
void graphics_locks_measure(LockSet *set)
{
    volatile uint32_t *frame = CONS32_GFX2_SLOT(0);
    uint32_t flags = frame[FRAME_FLAGS];

    memset(set->frame, 0, sizeof(set->frame));
    if (flags & FRAME_RASTER_VALID) {
        mark(set->frame, frame[0], RASTER_PAGE_BYTES);
        mark(set->frame, frame[1], RASTER_PAGE_BYTES);
    }
    if (flags & FRAME_SCENE_VALID) {
        mark(set->frame, frame[2], SCENE_PAGE_BYTES);
        mark(set->frame, frame[3], SCENE_PAGE_BYTES);
    }
    memcpy(set->pages, set->frame, sizeof(set->pages));
    mark_surfaces(set->pages, *CONS32_GFX2_VRAM_SIZE);
}

/* Whether the mask has a page of the range. An upload chunk spans one page, at most two. */
bool graphics_locks_touch(const uint32_t *mask, uint32_t vram, uint32_t bytes)
{
    uint32_t page = vram >> LOCK_PAGE_SHIFT;
    uint32_t last = (vram + (bytes - 1u)) >> LOCK_PAGE_SHIFT;

    if (last < page || last - page >= MASK_PAGES) {
        return true;
    }
    for (; page <= last; page++) {
        uint32_t bit = page & (MASK_PAGES - 1u);
        if (mask[bit >> 5] & (1u << (bit & 31u))) {
            return true;
        }
    }
    return false;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
