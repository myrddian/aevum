/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_test.h"

#include "../../hardware/devices/gfx2_cp.h"

static void demand(Gfx2Cp *cp, uint32_t space, uint32_t address, uint32_t fills)
{
    gfx2_cache_read(cp, space, address, 1);
    assert(gfx2_word(cp->memory, GFX2_CACHE_FILLS) == fills);
    assert(gfx2_cache_valid(cp->memory));
}

static void conflicts(uint32_t ways)
{
    uint8_t *state = gfx2_machine();
    assert(cons32_gfx_cache_ways(state) == 2);
    assert(!cons32_gfx_set_cache_ways(state, 0));
    assert(!cons32_gfx_set_cache_ways(state, 3));
    assert(cons32_gfx_set_cache_ways(state, ways));
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    assert(cons32_gfx_cache_ways(state) == ways);
    Gfx2Cp cp = {.memory = state, .fill_limit = 100};
    uint32_t space = GFX2_SPACE_INPUT;
    demand(&cp, space, 0, 1);
    demand(&cp, space, GFX2_MIN_INPUT, 2);
    demand(&cp, space, 0, ways == 2 ? 2 : 3);
    demand(&cp, space, 2 * GFX2_MIN_INPUT, ways == 2 ? 3 : 4);
    demand(&cp, space, 0, ways == 2 ? 3 : 5);
    demand(&cp, space, GFX2_MIN_INPUT, ways == 2 ? 4 : 6);
    gfx2_word_write(state, GFX2_FRAME_STARTED, 1);
    assert(!cons32_gfx_set_cache_ways(state, ways));
    free(state);
}

static void hints_and_writes(void)
{
    uint8_t *state = gfx2_machine();
    Gfx2Cp cp = {.memory = state, .fill_limit = 100};
    uint32_t space = GFX2_SPACE_INPUT;
    uint32_t b = GFX2_MIN_INPUT / 2;
    demand(&cp, space, 0, 1);
    gfx2_cache_hint(&cp, space, b);
    gfx2_cache_hint(&cp, space, 2 * b);
    gfx2_cache_hint(&cp, space, b);
    demand(&cp, space, 2 * b, 3);
    demand(&cp, space, 0, 3);
    demand(&cp, GFX2_SPACE_MAP, 0, 4);
    gfx2_cache_invalidate(state, b, 1);
    demand(&cp, space, 0, 4);
    gfx2_cache_invalidate(state, 1, 1);
    demand(&cp, space, 2 * b, 4);
    demand(&cp, space, 0, 5);
    demand(&cp, GFX2_SPACE_MAP, 0, 6);
    gfx2_cache_invalidate(state, 2 * b, 1);
    demand(&cp, space, 0, 6);
    demand(&cp, space, 2 * b, 7);
    gfx2_cache_read(&cp, space, 127, 2);
    demand(&cp, space, 128, 8);
    free(state);
}

void test_gfx2_cache(void)
{
    conflicts(1);
    conflicts(2);
    hints_and_writes();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
