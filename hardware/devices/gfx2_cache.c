/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_profile.h"

#include <stddef.h>
#include <string.h>

_Static_assert(GFX2_CACHE_BYTES <= CONS32_FRAME_BYTES, "tags fit the retired V2 range");

/* Model a coherent read-only cache by its tags. VRAM already holds the exact
 * bytes of every valid line, including split samples. Avoid a duplicate data
 * array and keep the explicit scratch address space independent. */
static uint32_t lines(const uint8_t *state, uint32_t space)
{
    return reg_read(state, space == GFX2_SPACE_INPUT ? TRAM_INPUT_BYTES : TRAM_MAP_BYTES) /
           GFX2_CACHE_LINE;
}

uint32_t cons32_gfx_cache_ways(const uint8_t *state)
{
    return graphics_is_v2(state) ? 1 + gfx2_word(state, GFX2_CACHE_TWO_WAY) : 0;
}

uint32_t cons32_gfx_set_cache_ways(uint8_t *state, uint32_t ways)
{
    if (!graphics_is_v2(state) || (ways != 1 && ways != 2) ||
        gfx2_word(state, GFX2_FRAME_STARTED) != 0 ||
        gfx2_word(state, GFX2_FRAME_STATE) != GFX2_FRAME_IDLE ||
        gfx2_word(state, GFX2_COMMIT_STATE) != 0) {
        return 0;
    }
    memset(state, 0, GFX2_CACHE_BYTES);
    gfx2_word_write(state, GFX2_CACHE_TWO_WAY, ways - 1);
    return 1;
}

/* In the snapshot each set holds the most recent tag first. Hardware can
 * keep the data stationary and use one replacement bit per pair. */
static uint32_t entry(const uint8_t *state, uint32_t space, uint32_t block, uint32_t ways)
{
    uint32_t base = space == GFX2_SPACE_INPUT ? 0 : TRAM_INPUT_MAX / GFX2_CACHE_LINE;
    uint32_t sets = lines(state, space) / ways;
    return 4 * (base + ways * (block & (sets - 1)));
}

bool gfx2_cache_valid(const uint8_t *state)
{
    uint32_t ways = cons32_gfx_cache_ways(state);
    if (ways != 1 && ways != 2) {
        return false;
    }
    uint32_t limit = reg_read(state, VRAM_BYTES) / GFX2_CACHE_LINE;
    for (uint32_t space = GFX2_SPACE_INPUT; space <= GFX2_SPACE_MAP; space++) {
        uint32_t first = entry(state, space, 0, ways);
        uint32_t size = space == GFX2_SPACE_INPUT ? TRAM_INPUT_MAX : TRAM_MAP_MAX;
        for (uint32_t i = 0; i < size / GFX2_CACHE_LINE; i += ways) {
            uint32_t offset = first + 4 * i;
            uint32_t recent = le_read(state + offset);
            uint32_t older = ways == 2 ? le_read(state + offset + 4) : 0;
            if (recent > limit || older > limit ||
                (recent && entry(state, space, recent - 1, ways) != offset) ||
                (older &&
                 (!recent || older == recent || entry(state, space, older - 1, ways) != offset))) {
                return false;
            }
        }
    }
    return true;
}

void gfx2_cache_invalidate(uint8_t *state, uint32_t first, uint32_t bytes)
{
    if (!bytes) {
        return;
    }
    uint32_t ways = cons32_gfx_cache_ways(state);
    uint32_t last = (first + bytes - 1) / GFX2_CACHE_LINE;
    for (uint32_t space = GFX2_SPACE_INPUT; space <= GFX2_SPACE_MAP; space++) {
        for (uint32_t block = first / GFX2_CACHE_LINE; block <= last; block++) {
            uint8_t *tag = state + entry(state, space, block, ways);
            uint32_t older = ways == 2 ? le_read(tag + 4) : 0;
            if (le_read(tag) == block + 1) {
                le_write(tag, older);
            } else if (older != block + 1) {
                continue;
            }
            if (ways == 2) {
                le_write(tag + 4, 0);
            }
        }
    }
}

enum probe_kind { HINT, ROW_TABLE, SAMPLE };

static void probe(const Gfx2Cp *cp, uint32_t space, uint32_t block, enum probe_kind kind)
{
    uint8_t *state = cp->memory;
    uint32_t ways = 1 + gfx2_word(state, GFX2_CACHE_TWO_WAY);
    uint8_t *tag = state + entry(state, space, block, ways);
    uint32_t recent = le_read(tag);
    if (recent == block + 1) {
        return;
    }
    if (kind == HINT && recent) {
        /* Fill only a vacant way, leaving demand recency intact. */
        if (ways == 1 || le_read(tag + 4)) {
            return;
        }
        le_write(tag + 4, block + 1);
    } else {
        le_write(tag, block + 1);
        if (ways == 2) {
            uint32_t older = le_read(tag + 4);
            le_write(tag + 4, recent);
            if (older == block + 1) {
                return;
            }
        }
    }
    uint32_t fills = gfx2_word(state, GFX2_CACHE_FILLS);
    if (fills < cp->fill_limit) {
        gfx2_word_write(state, GFX2_CACHE_FILLS, fills + 1);
        if (cp->profile != NULL) {
            gfx2_profile_refill(cp->profile, space, block, kind != SAMPLE);
        }
    }
}

/* An advisory setup LOAD warms at most one empty line. Never evict for a hint. */
void gfx2_cache_hint(const Gfx2Cp *cp, uint32_t space, uint32_t first)
{
    probe(cp, space, first / GFX2_CACHE_LINE, HINT);
}

/* The caller checked the complete sample against its validated VRAM extent. */
const uint8_t *gfx2_cache_read(const Gfx2Cp *cp, uint32_t space, uint32_t first, uint32_t bytes)
{
    uint32_t last = (first + bytes - 1) / GFX2_CACHE_LINE;
    for (uint32_t block = first / GFX2_CACHE_LINE; block <= last; block++) {
        probe(cp, space, block, bytes == 4 ? ROW_TABLE : SAMPLE);
    }
    if (cp->profile != NULL) {
        gfx2_profile_read(cp->profile, space, first, bytes,
                          lines(cp->memory, space) * GFX2_CACHE_LINE);
    }
    return cp->memory + gfx2_offset_vram(cp->memory) + first;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
