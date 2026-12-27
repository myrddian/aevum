/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "probe.h"

#include <string.h>

/* LIBG2's palette and display calls (spec/abi/libg2-v1.md#palette-and-display): the raster
 * palette, the font and the Display Copper
 * (display_copper.c). The suite puts build/font8x16.bin on the disk at FONT_FILE. */

#define RASTER_PALETTE ((volatile uint32_t *)0xF0050000)
#define FONT_FILE "/BIN/TST/FONT.BIN"

static uint32_t colours[256];
static uint32_t back[256];

/* palette: 256 raster entries are written and read back; a bad palette, range or colour is
 * INVALID and writes nothing. */
static int32_t palette(void)
{
    for (uint32_t i = 0; i < 256u; i++) {
        colours[i] = ((i * 0x010203u) ^ 0x405060u) & 0xFFFFFFu;
    }
    OK(g2_palette_set(AEVUM_G2_PALETTE_RASTER, 0, colours, 256u));
    OK(g2_palette_get(AEVUM_G2_PALETTE_RASTER, 0, back, 256u));
    CHECK(memcmp(colours, back, sizeof(colours)) == 0 && RASTER_PALETTE[200] == colours[200]);
    uint32_t first = colours[0];
    colours[0] = 0x123456u;
    colours[5] = 0x1000000u;
    CHECK(g2_palette_set(0, 0, colours, 6u) == AEVUM_DEVICE_INVALID && RASTER_PALETTE[0] == first);
    CHECK(g2_palette_set(1u, 0, colours, 1u) == AEVUM_DEVICE_INVALID);
    CHECK(g2_palette_get(1u, 0, back, 1u) == AEVUM_DEVICE_INVALID);
    CHECK(g2_palette_set(0, 250u, colours, 7u) == AEVUM_DEVICE_INVALID);
    CHECK(g2_palette_get(0, 0, (uint32_t *)((uint32_t)back + 2u), 1u) == AEVUM_DEVICE_INVALID);
    return 0;
}

/* font: g2_font_read gives the rows of the font file. */
static int32_t font(void)
{
    uint8_t rows[32];
    uint8_t file[16];

    CHECK(FileReadAt(FONT_FILE, file, 16u, 1040u) == 4096);
    OK(g2_font_read(65u, rows, 1u));
    CHECK(memcmp(rows, file, 16u) == 0);
    CHECK(g2_font_read(255u, rows, 2u) == AEVUM_DEVICE_INVALID);
    return 0;
}

int32_t main(void)
{
    int32_t result = 0;

    if (g2_open(AEVUM_G2_1024, 0) != AEVUM_DEVICE_OK) {
        result = __LINE__;
    }
    int32_t (*const tests[])(void) = {palette, font, probe_copper};
    for (uint32_t i = 0; result == 0 && i < sizeof(tests) / sizeof(tests[0]); i++) {
        result = tests[i]();
    }
    if (result == 0 && g2_close() != AEVUM_DEVICE_OK) {
        result = __LINE__;
    }
    if (result) {
        Print("LIBG2 display check %d\n", result);
        return 1;
    }
    Print("LIBG2 display checks passed\n");
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
