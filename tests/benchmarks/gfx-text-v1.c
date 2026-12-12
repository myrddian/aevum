/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../integration/kernel/libgfx/probe.h"

#include <string.h>

/* Match the LIBG2 probe's warm glyphs, string lengths and single edit. */
static uint8_t glyphs[128];

static int32_t sample(uint32_t count)
{
    memset(glyphs, 'A', count);
    for (uint32_t i = 0; i < 5; i++) {
        glyphs[count / 2] = i == 0 || i == 4 ? 'B' : 'A';
        uint32_t start = TimeEdges();
        OK(gfx_text(0, 0, glyphs, count, 15, CONS32_GFX_TRANSPARENT));
        uint32_t edges = TimeEdges() - start;
        uint32_t cost = count * *CONS32_BLIT_EDGES;
        OK(gfx_present(NULL));
        if (i >= 3) {
            Print("gb glyphs %u changed %u call %u blit %u\n", count, i - 3, edges, cost);
        }
    }
    return 0;
}

static int32_t run(void)
{
    OK(gfx_open(CONS32_GFX_BUFFERED_1024, 0));
    CHECK(sample(1) == 0);
    CHECK(sample(40) == 0);
    CHECK(sample(128) == 0);
    OK(gfx_close());
    return 0;
}

int32_t main(void)
{
    int32_t result = run();
    Print("gb end %d\n", result);
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
