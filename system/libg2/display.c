/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"

/* The presentation registers and the raster region table (spec/abi/libg2-v1.md#palette-and-
 * display), each written in one guarded span. The library keeps the presentation words it
 * wrote last for g2_restore (design ruling V11). */

#define PRESENT_CONTROL_LIMIT 3u
#define KEY_LIMIT 255u
#define REGION_FIELD_LIMIT 0xFFFFu

static void region_write(uint32_t index, uint32_t origin, uint32_t size, uint32_t source,
                         uint32_t scroll)
{
    *AEVUM_REGION(index, 0) = origin;
    *AEVUM_REGION(index, 1) = size;
    *AEVUM_REGION(index, 2) = source;
    *AEVUM_REGION(index, 3) = scroll;
}

/* Region 0 covers the 1024 x 768 screen and the others are off, as LIBGFX v1's open and close
 * leave the table. One call writes the 16 words of regions 4 x group to 4 x group + 3. */
void g2_regions_reset(uint32_t group)
{
    for (uint32_t index = 4u * group; index < 4u * group + 4u; index++) {
        region_write(index, 0, index == 0 ? AEVUM_PACK_XY(1024, 768) : 0, 0, 0);
    }
}

AevumDeviceStatus g2_present(const AevumG2Present *p)
{
    AevumDeviceStatus status = g2_access();

    if (status == AEVUM_DEVICE_OK && g2_state.single_raster) {
        return AEVUM_DEVICE_FAULT_UNAVAILABLE;
    }

    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    if (!g2_word_buffer(p, sizeof(*p))) {
        return AEVUM_DEVICE_INVALID;
    }
    AevumG2Present value = *p;
    if (value.control > PRESENT_CONTROL_LIMIT || value.key > KEY_LIMIT) {
        return AEVUM_DEVICE_INVALID;
    }
    uint32_t enabled = g2_guard_begin(&status);
    if (status == AEVUM_DEVICE_OK) {
        *AEVUM_PRESENT_ORIGIN = value.origin;
        *AEVUM_PRESENT_CLIP_ORIGIN = value.clip_origin;
        *AEVUM_PRESENT_CLIP_SIZE = value.clip_size;
        *AEVUM_PRESENT_KEY = value.key;
        *AEVUM_PRESENT_CONTROL = value.control;
        g2_state.present[0] = value.control;
        g2_state.present[1] = value.origin;
        g2_state.present[2] = value.clip_origin;
        g2_state.present[3] = value.clip_size;
        g2_state.present[4] = value.key;
    }
    g2_guard_end(enabled);
    return status;
}

static bool region_valid(const AevumG2Region *r)
{
    return r->x <= REGION_FIELD_LIMIT && r->y <= REGION_FIELD_LIMIT && r->w <= REGION_FIELD_LIMIT &&
           r->h <= REGION_FIELD_LIMIT && r->source_x <= REGION_FIELD_LIMIT &&
           r->source_y <= REGION_FIELD_LIMIT && r->scroll_x <= REGION_FIELD_LIMIT &&
           r->scroll_y <= REGION_FIELD_LIMIT;
}

AevumDeviceStatus g2_region_set(uint32_t index, const AevumG2Region *r)
{
    AevumDeviceStatus status = g2_access();

    if (status == AEVUM_DEVICE_OK && g2_state.single_raster) {
        return AEVUM_DEVICE_FAULT_UNAVAILABLE;
    }

    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    if (index >= AEVUM_REGION_COUNT || !g2_word_buffer(r, sizeof(*r)) || !region_valid(r)) {
        return AEVUM_DEVICE_INVALID;
    }
    uint32_t enabled = g2_guard_begin(&status);
    if (status == AEVUM_DEVICE_OK) {
        region_write(index, AEVUM_PACK_XY(r->x, r->y), AEVUM_PACK_XY(r->w, r->h),
                     AEVUM_PACK_XY(r->source_x, r->source_y),
                     AEVUM_PACK_XY(r->scroll_x, r->scroll_y));
    }
    g2_guard_end(enabled);
    return status;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
