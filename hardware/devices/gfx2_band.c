/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_cp.h"
#include "gfx2_profile.h"

#include <string.h>

/* Bands (command-list ISA v1, §Dispatch, §Band replay; rulings C5 and D1-D3). BANDS opens a band
 * over a target surface, and ENDB stores the band's rows from its buffer and sends the walker
 * back to the first body command, so every replay is decoded, counted and charged like any other
 * command. Every check reads set data, CP state and machine parameters only, never device
 * memory (ruling T13). */

#define BANDS_IMM_RESERVED UINT32_C(0xffe0)
#define BAND_HEIGHT_MAX UINT32_C(1024)
#define BAND_WIDTH_MAX UINT32_C(1024)
#define BAND_FORMAT 3 /* 8 bpp. */
#define BAND_STORE_BASE UINT32_C(32)
#define BAND_ROW_EDGES UINT32_C(8)

/* Wp: the width rounded up to a multiple of 4, a whole number of pixel groups. */
static uint32_t band_pitch(const Gfx2Surface *target)
{
    return (target->width + 3) & ~UINT32_C(3);
}

/* Ruling D1 after the encoding: DESCRIPTOR, TRANSFER, then BOUNDS. The width is at most 4,096
 * and h at most 1,024, so Wp x h cannot wrap. */
static uint32_t target_code(const Gfx2Cp *cp, const uint8_t *state, uint32_t slot,
                            uint32_t height, uint32_t format, Gfx2Surface *target)
{
    if (!gfx2_surface_read(cp->set, slot, target) || target->format != BAND_FORMAT) {
        return GFX2_DESCRIPTOR;
    }
    if (target->space != GFX2_SPACE_VRAM || target->role >= GFX2_ROLE_RASTER_FRONT) {
        return GFX2_TRANSFER;
    }
    uint32_t bytes = format ? 1u << (format - 1) : 1;
    if (format && (target->role || ((target->base | target->stride) & 3u) ||
                   target->width % bytes)) {
        return GFX2_TRANSFER;
    }
    if (target->width > BAND_WIDTH_MAX * bytes ||
        (uint64_t)band_pitch(target) * height > reg_read(state, TRAM_OUTPUT_BYTES)) {
        return GFX2_BOUNDS;
    }
    return GFX2_VALID;
}

/* Bands do not nest, and BANDS needs empty loop and call stacks, so the body's first command is
 * reached again with the same stacks. BANDS is decoded once and charged one edge per band
 * (ruling D2). */
uint32_t gfx2_band_open(Gfx2Cp *cp, const uint8_t *state, uint32_t header, uint32_t height)
{
    uint32_t imm = GFX2_IMM(header);
    uint32_t format = graphics_is_compact(state) ? imm >> 5 : 0;
    imm &= graphics_is_compact(state) ? 31u : 0xffffu;
    if (format > 3 || (imm & BANDS_IMM_RESERVED) || height < 1 || height > BAND_HEIGHT_MAX) {
        return GFX2_ENCODING;
    }
    if (cp->band.open || cp->loop_depth != 0 || cp->call_depth != 0) {
        return GFX2_NESTING;
    }
    Gfx2Surface target;
    uint32_t code = target_code(cp, state, imm, height, format, &target);
    if (code != GFX2_VALID) {
        return code;
    }
    uint32_t count = (target.height + height - 1) / height;
    gfx2_cp_charge(cp, count, 0);
    cp->band = (Gfx2Band){.target = imm, .height = height, .count = count, .body = cp->next,
                          .format = format, .open = true};
    return GFX2_VALID;
}

/* The target of the open band. BANDS read it from the same set, so the read cannot fail. */
static Gfx2Surface band_target(const Gfx2Cp *cp)
{
    Gfx2Surface target = {0};
    (void)gfx2_surface_read(cp->set, cp->band.target, &target);
    return target;
}

uint32_t gfx2_band_top(const Gfx2Cp *cp)
{
    return cp->band.index * cp->band.height;
}

/* Target rows [b x h, min((b + 1) x h, height)). b is below ceil(height / h), so top is below
 * the height. */
uint32_t gfx2_band_rows(const Gfx2Cp *cp)
{
    uint32_t left = band_target(cp).height - gfx2_band_top(cp);
    return left < cp->band.height ? left : cp->band.height;
}

uint32_t gfx2_band_pitch(const Gfx2Cp *cp)
{
    Gfx2Surface target = band_target(cp);
    return band_pitch(&target);
}

uint8_t *gfx2_band_buffer(const Gfx2Cp *cp)
{
    if (cp->memory == NULL) {
        return NULL;
    }
    return cp->memory + gfx2_offset_tram_output(cp->memory, cp->band.index & 1u);
}

/* The implicit store (ruling C5): row r of the band goes from buffer byte r x Wp to target byte
 * BASE + (top + r) x STRIDE, width bytes a row, into the target's space or its resolved back
 * page. The extents are formed in 64 bits before any pointer. BANDS kept rows x Wp inside the
 * buffer, and validation kept the target's extent inside its space or page (ruling T1), so
 * both guards hold on every validated set; a store that failed one would move nothing. */
static void band_store(const Gfx2Cp *cp, const Gfx2Surface *target, uint32_t rows)
{
    uint64_t pitch = band_pitch(target);
    uint64_t top = gfx2_band_top(cp);
    uint64_t source_end = (rows - 1) * pitch + target->width;
    if (source_end > reg_read(cp->memory, TRAM_OUTPUT_BYTES) || top + rows > target->height) {
        return;
    }
    const uint8_t *source = gfx2_band_buffer(cp);
    uint8_t *destination = gfx2_surface_memory(cp, target) + target->base;
    if (cp->profile != NULL) {
        gfx2_profile_rows(cp->profile,
                          (uint32_t)(destination - cp->memory - gfx2_offset_vram(cp->memory) +
                                     top * target->stride),
                          target->stride, target->width, rows);
    }
    for (uint64_t row = 0; row < rows; row++) {
        uint32_t base = (uint32_t)(destination - cp->memory) - gfx2_offset_vram(cp->memory);
        gfx2_cache_invalidate(cp->memory, base + (uint32_t)(top + row) * target->stride,
                              target->width);
        memcpy(destination + (top + row) * target->stride, source + row * pitch, target->width);
    }
}

/* ENDB needs an open band and the stacks BANDS had, which are empty (ruling D3). It is decoded
 * and charged once per band (ruling D2). */
uint32_t gfx2_band_close(Gfx2Cp *cp)
{
    if (!cp->band.open || cp->loop_depth != 0 || cp->call_depth != 0) {
        return GFX2_NESTING;
    }
    if (cp->band.format && !cp->band.populated) {
        return GFX2_STATE;
    }
    cp->band.populated = false;
    Gfx2Surface target = band_target(cp);
    uint32_t rows = gfx2_band_rows(cp);
    uint32_t ticks = BAND_STORE_BASE + BAND_ROW_EDGES * rows;
    if (cp->memory != NULL && graphics_is_compact(cp->memory)) {
        uint32_t page = (uint32_t)(gfx2_surface_memory(cp, &target) - cp->memory) -
                        gfx2_offset_vram(cp->memory);
        uint32_t first = page + target.base + gfx2_band_top(cp) * target.stride;
        ticks = gfx2_compact_write_ticks(first, target.stride, target.width, rows);
    }
    gfx2_cp_charge(cp, ticks, (uint64_t)target.width * rows);
    if (cp->memory != NULL) {
        band_store(cp, &target, rows);
    }
    if (cp->band.index + 1 < cp->band.count) {
        cp->band.index++;
        cp->next = cp->band.body;
    } else {
        cp->band.open = false;
    }
    return GFX2_VALID;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
