/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_profile.h"

#include <stdlib.h>

/* The pre-pass of command-list ISA v1 (§Validation) and the frame run (§Sequential
 * equivalence). Both run gfx2_walk; only the pre-pass checks the frame descriptor and then the
 * surface descriptors (ruling T1), each reporting index 0. */

/* A page word: a multiple of 4, or of 4,096 for a true-colour raster page (ADR 0071), and the
 * page inside VRAM. */
static uint32_t page_code(uint32_t address, uint32_t bytes, uint32_t vram, bool bounds)
{
    if (!bounds) {
        uint32_t align = bytes == GFX2_TRUECOLOUR_PAGE_BYTES ? 4095u : 3u;
        return (address & align) ? GFX2_DESCRIPTOR : GFX2_VALID;
    }
    return (uint64_t)address + bytes > vram ? GFX2_BOUNDS : GFX2_VALID;
}

static uint32_t page_bytes(const uint8_t *state, uint32_t page)
{
    return page < 2 ? gfx2_raster_page_bytes(state) : GFX2_SCENE_PAGE_BYTES;
}

/* The words of slot 0 other than the pages: reserved words, flags and the scene size. */
static uint32_t frame_words_code(const uint8_t *set, bool compact)
{
    for (uint32_t word = 6; word < GFX2_SLOT_WORDS; word++) {
        if (gfx2_slot_word(set, 0, word) != 0) {
            return GFX2_DESCRIPTOR;
        }
    }
    uint32_t flags = gfx2_slot_word(set, 0, 5);
    if (compact) {
        return (flags & ~(GFX2_RASTER_VALID | GFX2_RASTER_FLIP)) || flags == GFX2_RASTER_FLIP
                   ? GFX2_DESCRIPTOR
                   : GFX2_VALID;
    }
    uint32_t valid = flags & (GFX2_RASTER_VALID | GFX2_SCENE_VALID);
    if ((flags & ~UINT32_C(0x33)) || ((flags >> 4) & ~valid)) {
        return GFX2_DESCRIPTOR;
    }
    bool size_valid = gfx2_scene_size_valid(gfx2_slot_word(set, 0, 4));
    return (flags & GFX2_SCENE_VALID) && !size_valid ? GFX2_DESCRIPTOR : GFX2_VALID;
}

/* The pages of valid pairs are mutually disjoint. */
static uint32_t pages_disjoint_code(const uint8_t *set, const uint8_t *state)
{
    uint32_t flags = gfx2_slot_word(set, 0, 5);
    for (uint32_t a = 0; a < 4; a++) {
        for (uint32_t b = a + 1; b < 4; b++) {
            if (!(flags & (UINT32_C(1) << a / 2)) || !(flags & (UINT32_C(1) << b / 2))) {
                continue;
            }
            uint64_t start_a = gfx2_slot_word(set, 0, a);
            uint64_t start_b = gfx2_slot_word(set, 0, b);
            if (start_a < start_b + page_bytes(state, b) &&
                start_b < start_a + page_bytes(state, a)) {
                return GFX2_BOUNDS;
            }
        }
    }
    return GFX2_VALID;
}

/* The frame descriptor is checked first and reports index 0. The scene size is checked only
 * for a valid scene pair, since publication latches it only then. Page words are always
 * addresses inside VRAM; only the pages of valid pairs must be disjoint. */
uint32_t gfx2_metadata(const uint8_t *set, const uint8_t *state)
{
    uint32_t vram = reg_read(state, VRAM_BYTES);
    bool compact = graphics_is_compact(state);
    uint32_t pages = compact ? 2 : 4;
    uint32_t code = frame_words_code(set, compact);
    for (uint32_t pass = 0; pass < 2 && code == GFX2_VALID; pass++) {
        for (uint32_t page = 0; page < pages && code == GFX2_VALID; page++) {
            code =
                page_code(gfx2_slot_word(set, 0, page), page_bytes(state, page), vram, pass == 1);
        }
    }
    if (code == GFX2_VALID) {
        code = pages_disjoint_code(set, state);
    }
    return code == GFX2_VALID ? gfx2_surfaces_check(state, set) : code;
}

uint32_t gfx2_validate(const uint8_t *set, const uint8_t *state, uint32_t *cost, uint32_t *index)
{
    *index = 0;
    uint32_t code = gfx2_metadata(set, state);
    if (code != GFX2_VALID) {
        return code;
    }
    Gfx2Cp cp;
    gfx2_cp_reset(&cp, set);
    code = gfx2_walk(&cp, state, index);
    if (code != GFX2_VALID) {
        return code;
    }
    *cost = (uint32_t)gfx2_cp_frame_cost(&cp);
    return GFX2_VALID;
}

/* The immutable active list was checked at dispatch or on snapshot restore.
 * Apply its effects exactly once, after any wait for the preceding page flip. */
void gfx2_execute(uint8_t *state, void *profile, uint32_t elapsed)
{
    uint32_t index = 0;
    const uint8_t *set = gfx2_set_const(state, GFX2_ACTIVE);
    Gfx2Cp cp;
    gfx2_cp_reset(&cp, set);
    uint32_t base = gfx2_word(state, GFX2_FRAME_COST);
    cp.fill_limit = (GFX2_FRAME_COST_MAX - base) / GFX2_CACHE_COST;
    cp.memory = state;
    cp.profile = profile;
    if (profile != NULL) {
        gfx2_profile_begin(&cp, gfx2_word(state, GFX2_FRAME_COST));
    }
    cp.front[0] = gfx2_word(state, GFX2_RASTER_FRONT) & 1u;
    cp.front[1] = gfx2_word(state, GFX2_SCENE_FRONT) & 1u;
    if (gfx2_walk(&cp, state, &index) != GFX2_VALID) {
        abort(); /* The effect walk disagrees with the check walk: a model fault (ruling T13). */
    }
    uint32_t cost = base + gfx2_word(state, GFX2_CACHE_FILLS) * GFX2_CACHE_COST;
    gfx2_word_write(state, GFX2_FRAME_COST, cost);
    gfx2_word_write(state, GFX2_FRAME_REMAINING, cost > elapsed ? cost - elapsed : 0);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
