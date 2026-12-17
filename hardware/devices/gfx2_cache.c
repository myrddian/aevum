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
    if (graphics_is_compact(state)) {
        return ways == 2;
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

/* Build 51 vr_refill. Each set holds two 9-bit tags with four valid bits
 * and a scratch owner bit, followed by the next victim. Texture, managed map
 * and row-table demand use this same directory. A valid sector's content is
 * always the corresponding VRAM bytes. Keep scratch data separate so that
 * unwritten explicit addresses cannot expose cached VRAM. */
#define COMPACT_SETS 64u
#define COMPACT_LINE_BYTES 512u
#define COMPACT_SET_BYTES 12u
#define COMPACT_OWNED UINT32_C(0x8000)
#define COMPACT_VALID UINT32_C(0x000f)

_Static_assert(COMPACT_SETS * COMPACT_SET_BYTES <= GFX2_CACHE_BYTES,
               "compact tag directory fits the retired V2 range");

static bool same_line(uint32_t tag, uint32_t key)
{
    return (tag & COMPACT_VALID) && (tag >> 4) == key;
}

static bool compact_hit(uint8_t *state, uint32_t block)
{
    uint8_t *set = state + ((block >> 2) & 63) * COMPACT_SET_BYTES;
    uint32_t key = block >> 8;
    uint32_t sector = 1u << (block & 3);
    uint32_t low = le_read(set);
    uint32_t high = le_read(set + 4);
    if (low == COMPACT_OWNED && high == COMPACT_OWNED) {
        return false;
    }
    bool upper = low == COMPACT_OWNED ||
                 (high != COMPACT_OWNED && !same_line(low, key) &&
                  (same_line(high, key) || ((low & COMPACT_VALID) &&
                                            (!(high & COMPACT_VALID) || le_read(set + 8)))));
    uint32_t tag = upper ? high : low;
    le_write(set + 8, !upper);
    uint32_t old = same_line(tag, key) ? tag & COMPACT_VALID : 0;
    le_write(set + (upper ? 4 : 0), (key << 4) | old | sector);
    return (old & sector) != 0;
}

/* Explicit input byte 15 picks the way. A masked first write takes the line
 * until reset. Clear once, before any destination byte of the transfer. */
void gfx2_cache_claim(uint8_t *state, uint32_t first, uint32_t bytes)
{
    if (!graphics_is_compact(state) || !bytes) {
        return;
    }
    uint32_t last = (first + bytes - 1) / COMPACT_LINE_BYTES;
    for (uint32_t line = first / COMPACT_LINE_BYTES; line <= last; line++) {
        uint8_t *tag = state + (line & 63) * COMPACT_SET_BYTES + 4 * (line >> 6);
        if (le_read(tag) != COMPACT_OWNED) {
            le_write(tag, COMPACT_OWNED);
            memset(state + gfx2_offset_tram_input(state) + line * COMPACT_LINE_BYTES, 0,
                   COMPACT_LINE_BYTES);
        }
    }
}

static void compact_invalidate(uint8_t *state, uint32_t first, uint32_t last)
{
    for (uint32_t block = first; block <= last; block++) {
        uint8_t *set = state + ((block >> 2) & 63) * COMPACT_SET_BYTES;
        for (uint32_t way = 0; way < 2; way++) {
            uint8_t *tag = set + 4 * way;
            uint32_t old = le_read(tag);
            if (same_line(old, block >> 8)) {
                le_write(tag, old & ~(1u << (block & 3)));
            }
        }
    }
}

bool gfx2_cache_valid(const uint8_t *state)
{
    if (graphics_is_compact(state)) {
        for (uint32_t i = 0; i < COMPACT_SETS; i++) {
            const uint8_t *set = state + i * COMPACT_SET_BYTES;
            uint32_t a = le_read(set);
            uint32_t b = le_read(set + 4);
            if ((a != COMPACT_OWNED && a >= 8192) || (b != COMPACT_OWNED && b >= 8192) ||
                ((b & COMPACT_VALID) && same_line(a, b >> 4)) || le_read(set + 8) > 1) {
                return false;
            }
        }
        return true;
    }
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
    if (graphics_is_compact(state)) {
        compact_invalidate(state, first / GFX2_CACHE_LINE, last);
        return;
    }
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

static bool reference_hit(const Gfx2Cp *cp, uint32_t space, uint32_t block, enum probe_kind kind)
{
    uint8_t *state = cp->memory;
    uint32_t ways = 1 + gfx2_word(state, GFX2_CACHE_TWO_WAY);
    uint8_t *tag = state + entry(state, space, block, ways);
    uint32_t recent = le_read(tag);
    if (recent == block + 1) {
        return true;
    }
    if (kind == HINT && recent) {
        /* Fill only a vacant way, leaving demand recency intact. */
        if (ways == 1 || le_read(tag + 4)) {
            return true;
        }
        le_write(tag + 4, block + 1);
    } else {
        le_write(tag, block + 1);
        if (ways == 2) {
            uint32_t older = le_read(tag + 4);
            le_write(tag + 4, recent);
            if (older == block + 1) {
                return true;
            }
        }
    }
    return false;
}

static void probe(const Gfx2Cp *cp, uint32_t space, uint32_t block, enum probe_kind kind)
{
    uint8_t *state = cp->memory;
    bool hit = graphics_is_compact(state) ? kind == HINT || compact_hit(state, block)
                                          : reference_hit(cp, space, block, kind);
    if (cp->profile != NULL && kind == SAMPLE) {
        Gfx2PpStats *stats = gfx2_profile_stats(cp->profile);
        stats->hits += hit;
        stats->misses += !hit;
    }
    if (hit) {
        return;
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
