/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

/* The true-colour raster of ADR 0071 on the compact model, matching
 * fpga/test/compact/truecolour_test.sv: three word-band DRAWs into the raster back page, shown
 * from VRAM after the flip. */

#include "gfx2_draw_test.h"

#define RASTER UINT32_C(0xf005c010)
#define TC_PAGE1 UINT32_C(0x00300000)
#define TC_PITCH UINT32_C(4096)
#define TC_W 37
#define TC_H 20
#define TC_X0 8
#define TC_Y0 4
#define UNI0 UINT32_C(0x12010000)
#define WORD_BANDS UINT32_C(0x22010061)

static const uint32_t colour[3] = {0x00112233, 0x00a0b0c0, 0x00ff0102};

static uint8_t *tc_machine(void)
{
    uint8_t *state = calloc(GFX2_COMPACT_BYTES, 1);
    assert(state != NULL);
    assert(cons32_devices_configure(state, GFX2_COMPACT_BYTES, CONS32_GRAPHICS_COMPACT,
                                    GFX2_MIN_INPUT, GFX2_MIN_MAP, GFX2_MIN_OUTPUT,
                                    GFX2_MIN_VRAM) == GFX2_COMPACT_BYTES);
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    return state;
}

/* RASTER takes 0-3 on the compact board and 0-1 on the reference V2; caps bit 5 says so. */
static void tc_register(void)
{
    uint8_t *state = tc_machine();
    assert(gfx2_reg(state, 0x370) == 63);
    assert(gfx2_write(state, RASTER, 4) == gfx2_refusal(CONS32_REFUSAL_VALUE));
    assert(gfx2_write(state, RASTER, 3) == CONS32_BUS_READY);
    assert(gfx2_reg(state, 0x010) == 3 && cons32_devices_valid(state) == 1);
    free(state);
    state = gfx2_machine();
    assert(gfx2_write(state, RASTER, 2) == gfx2_refusal(CONS32_REFUSAL_VALUE));
    gfx2_free(state);
}

/* The program LDU R1, U0 / RESULT R1, the target in the raster back page and the list. */
static void tc_set(DrawSet *set)
{
    static const uint32_t fill[4] = {0, 0x50880000, 0, 0x68100000};
    static const uint32_t list[] = {WORD_BANDS, 8, PROG_BACKDROP,
                                    UNI0, colour[0], DRAW, 0, SIZE(TC_W, TC_H),
                                    UNI0, colour[1], DRAW, SIZE(3, 5), SIZE(10, 7),
                                    UNI0, colour[2], DRAW, SIZE(0xfffe, 15), SIZE(50, 9),
                                    ENDB, 0};
    memset(set, 0, sizeof *set);
    draw_set_program(set, 32, fill, 2);
    draw_set_surface(set, 1, TC_Y0 * TC_PITCH + 4 * TC_X0, SIZE(4 * TC_W, TC_H), TC_PITCH,
                     SURFACE_ROLE(1));
    draw_set_list(set, list, sizeof list / 4);
    set->slot[0][0] = 0;
    set->slot[0][1] = TC_PAGE1;
    set->slot[0][5] = 0x11;
}

static uint32_t tc_expected(uint32_t x, uint32_t y)
{
    int32_t sx = (int32_t)x, sy = (int32_t)y;
    if (sx >= -2 && sx < 48 && sy >= 15 && sy < 24) {
        return colour[2];
    }
    if (sx >= 3 && sx < 13 && sy >= 5 && sy < 12) {
        return colour[1];
    }
    return colour[0];
}

/* Frame pages must be 4 KiB aligned and 3 MiB apart in true colour. */
static void tc_pages(void)
{
    uint8_t *state = tc_machine();
    assert(gfx2_write(state, RASTER, 3) == CONS32_BUS_READY);
    DrawSet set;
    tc_set(&set);
    set.slot[0][1] = TC_PAGE1 - 4096;
    draw_set_put(&set, state);
    assert(gfx2_commit(state) == GFX2_BOUNDS);
    gfx2_put_slot(state, 0, 1, TC_PAGE1 + 4);
    assert(gfx2_commit(state) == GFX2_DESCRIPTOR);
    free(state);
}

static void tc_frame(void)
{
    uint8_t *state = tc_machine();
    assert(gfx2_write(state, RASTER, 3) == CONS32_BUS_READY);
    DrawSet set;
    tc_set(&set);
    draw_set_put(&set, state);
    assert(gfx2_commit(state) == 0);
    gfx2_run_frame(state);
    gfx2_ticks(state, 200000);
    assert(gfx2_frame_state(state) == GFX2_FRAME_COMPLETE && !gfx2_reg(state, 0x314));
    const uint8_t *page = gfx2_vram(state) + TC_PAGE1;
    for (uint32_t y = 0; y < 32; y++) {
        for (uint32_t x = 0; x < 64; x++) {
            uint32_t word = gfx2_le(page + y * TC_PITCH + 4 * x);
            bool inside = x >= TC_X0 && x < TC_X0 + TC_W && y >= TC_Y0 && y < TC_Y0 + TC_H;
            assert(word == (inside ? tc_expected(x - TC_X0, y - TC_Y0) : 0));
        }
    }
    gfx2_ticks(state, gfx2_edges_to_vblank(state));
    static uint8_t rgb[3 * 1024 * 768];
    uint32_t width = 0, height = 0;
    assert(cons32_video_compose(state, rgb, sizeof rgb, &width, &height));
    assert(width == 1024 && height == 768);
    const uint8_t *pixel = rgb + 3 * ((TC_Y0 + 6) * 1024 + TC_X0 + 4);
    assert(pixel[0] == 0xa0 && pixel[1] == 0xb0 && pixel[2] == 0xc0);
    pixel = rgb + 3 * (TC_Y0 * 1024 + TC_X0);
    assert(pixel[0] == 0x11 && pixel[1] == 0x22 && pixel[2] == 0x33);
    assert(rgb[0] == 0 && rgb[3 * 1024 * 768 - 1] == 0);
    free(state);
}

/* A second commit rewrites only the display pair. The released bank inherited the list, program
 * and target (ADR 0038 section 13, item 2), so the frame draws the same picture into page 0, as
 * the inherited-commit phase of truecolour_test.sv does. */
static void tc_inherit(void)
{
    uint8_t *state = tc_machine();
    assert(gfx2_write(state, RASTER, 3) == CONS32_BUS_READY);
    DrawSet set;
    tc_set(&set);
    draw_set_put(&set, state);
    assert(gfx2_commit(state) == 0);
    gfx2_run_frame(state);
    gfx2_ticks(state, 200000);
    gfx2_ticks(state, gfx2_edges_to_vblank(state));
    gfx2_put_slot(state, 0, 0, 0);
    gfx2_put_slot(state, 0, 1, TC_PAGE1);
    gfx2_put_slot(state, 0, 5, 0x11);
    assert(gfx2_commit(state) == 0);
    gfx2_run_frame(state);
    gfx2_ticks(state, 200000);
    assert(gfx2_frame_state(state) == GFX2_FRAME_COMPLETE && !gfx2_reg(state, 0x314));
    const uint8_t *page = gfx2_vram(state);
    for (uint32_t y = 0; y < TC_H; y++) {
        for (uint32_t x = 0; x < TC_W; x++) {
            uint32_t word = gfx2_le(page + (TC_Y0 + y) * TC_PITCH + 4 * (TC_X0 + x));
            assert(word == tc_expected(x, y));
        }
    }
    free(state);
}

/* The list g2_tc_fill and g2_tc_blit build (system/libg2/truecolour.c): a fill, a blit of a 16 x 8
 * XRGB asset and a repeated-row blit, each SURF, PROG and UNI before a band of its own target. */
static const uint32_t lib_fill[4] = {0, 0x50880000, 0, 0x68100000};
static const uint32_t lib_blit[14] = {0, 0x54800000, 0, 0x18980002, 0, 0x59000000, 0, 0x51880000,
                                      0, 0x0D230000, 0x19085000, 0, 0, 0x68400000};
#define ASSET UINT32_C(0x00800000)

static void lib_target(DrawSet *set, uint32_t slot, uint32_t x, uint32_t y, uint32_t w,
                       uint32_t h)
{
    draw_set_surface(set, slot, y * TC_PITCH + 4 * x, SIZE(4 * w, h), TC_PITCH, SURFACE_ROLE(1));
}

static void tc_library(void)
{
    static const uint32_t list[] = {
        0x110001A0, UNI0, 0x00405060, 0x22010063, 50, DRAW, 0, SIZE(100, 50), ENDB,
        0x10001100, 0x110006A1, UNI0, 0xFFFF, 0x22010064, 8, DRAW, 0, SIZE(16, 8), ENDB,
        0x10001200, 0x110006A1, UNI0, 0, 0x22010065, 6, DRAW, 0, SIZE(20, 6), ENDB, 0};
    uint8_t *state = tc_machine();
    assert(gfx2_write(state, RASTER, 3) == CONS32_BUS_READY);
    DrawSet set;
    memset(&set, 0, sizeof set);
    draw_set_program(&set, 160, lib_fill, 2);
    draw_set_program(&set, 161, lib_blit, 7);
    lib_target(&set, 3, 10, 10, 100, 50);
    lib_target(&set, 4, 200, 100, 16, 8);
    lib_target(&set, 5, 300, 200, 20, 6);
    draw_set_surface(&set, 17, ASSET, SIZE(64, 8), 64, 0x80000213);
    draw_set_surface(&set, 18, ASSET, SIZE(80, 1), 80, 0x80000213);
    draw_set_list(&set, list, sizeof list / 4);
    set.slot[0][1] = TC_PAGE1;
    set.slot[0][5] = 0x11;
    for (uint32_t i = 0; i < 160; i++) {
        gfx2_le_put(gfx2_vram(state) + ASSET + 4 * i, 0x00010203 * i);
    }
    draw_set_put(&set, state);
    assert(gfx2_commit(state) == 0);
    gfx2_run_frame(state);
    gfx2_ticks(state, 200000);
    assert(gfx2_frame_state(state) == GFX2_FRAME_COMPLETE && !gfx2_reg(state, 0x314));
    const uint8_t *page = gfx2_vram(state) + TC_PAGE1;
    assert(gfx2_le(page + 10 * TC_PITCH + 40) == 0x00405060);
    assert(gfx2_le(page + 59 * TC_PITCH + 4 * 109) == 0x00405060);
    assert(gfx2_le(page + 59 * TC_PITCH + 4 * 110) == 0);
    for (uint32_t y = 0; y < 8; y++) {
        for (uint32_t x = 0; x < 16; x++) {
            uint32_t word = gfx2_le(page + (100 + y) * TC_PITCH + 4 * (200 + x));
            assert(word == 0x00010203 * (16 * y + x));
        }
    }
    for (uint32_t y = 0; y < 6; y++) {
        assert(gfx2_le(page + (200 + y) * TC_PITCH + 4 * 319) == 0x00010203 * 19);
    }
    free(state);
}
void test_gfx2_truecolour(void)
{
    tc_register();
    tc_pages();
    tc_frame();
    tc_inherit();
    tc_library();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
