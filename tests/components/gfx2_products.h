// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef CONS32_GFX2_PRODUCTS_H
#define CONS32_GFX2_PRODUCTS_H

#include "gfx2_draw_test.h"

/* Signed packed I4 products, all 256 input bytes. Add 300 in R15 after the
 * same-pair table lookup, then reconstruct two bytes in the next pass. */
static inline void draw_set_products(DrawSet *dest, uint8_t *state, int expected[256])
{
    DrawSet set;
    draw_set_reset(&set);
    draw_set_surface(&set, 1, TARGET_BASE, SIZE(512, 1), 512, SURFACE_VRAM);
    draw_set_surface(&set, 2, TARGET_BASE + 1024, SIZE(256, 1), 256, 0x80000213);
    draw_set_surface(&set, 3, TARGET_BASE, SIZE(512, 1), 512, 0x80000213);
    draw_set_surface(&set, 4, TARGET_BASE + 2048, SIZE(256, 1), 256, SURFACE_VRAM);
    uint8_t *vram = gfx2_vram(state) + TARGET_BASE;
    draw_set_surface(&set, 5, TARGET_BASE + 3072, SIZE(256, 1), 256, SURFACE_VRAM);
    for (int i = 0; i < 256; i++) {
        int a = ((i >> 4) ^ 8) - 8;
        int b = ((i & 15) ^ 8) - 8;
        expected[i] = a * b + 300;
        vram[1024 + i] = (uint8_t)i;
        vram[3072 + i] = (uint8_t)(a * b);
    }
    const uint32_t multiply[] = {0x1e0004c0, 0x4bf80000, 0xc0, 0x1bf80018, 0xc0, 0x23f80018,
                                 0xc0, 0x07f8012c, 0x40, 0x68700000};
    const uint32_t map[] = {0, 0x54000000, 0, 0x18080001, 0x13001800, 0x04080001,
                            0x15001800, 0x19280008, 0, 0x14120000, 0, 0x1c080001, 0, 0x5c000000};
    draw_set_program(&set, 32, multiply, 5);
    draw_set_program(&set, 33, map, 7);
    const uint32_t list[] = {SURF(0, 2), 0x16000005, 0x11000420, BANDS1 | 64, 1,
                             DRAW, 0, SIZE(256, 1), ENDB, FENCE, SURF(0, 3), 0x11000621,
                             0x22010004, 1, DRAW, 0, SIZE(256, 1), ENDB, 0};
    draw_set_list(&set, list, sizeof list / 4);
    *dest = set;
}

#endif
