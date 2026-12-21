// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gfx2_products.h"
#include "../../hardware/devices/gfx2_pp.h"

#define REPEAT(n) (0x60000000u | ((n) - 1))
#define ENDREP 0x64000000u
#define JOB(off) (GFX2_PAGE + (off))

static void put(uint8_t *state, uint32_t offset, uint32_t value)
{
    assert(gfx2_write(state, JOB(offset), value) == CONS32_BUS_READY);
}

static void loops(void)
{
    DrawSet set;
    draw_set_reset(&set);
    uint32_t words[512] = {0};
    words[1] = REPEAT(256);
    words[3] = REPEAT(1);
    words[4] = 0xc0;
    words[5] = 0x07f80001;
    words[7] = ENDREP;
    words[511] = ENDREP;
    draw_set_program(&set, 224, words, 256);
    Gfx2Cp cp = {.set = draw_set_bytes(&set)};
    assert(!gfx2_program_decode(&cp, 224, 256, true));
    assert(cp.expanded == 1 + 256 * (3 + 251 + 1));
    assert(gfx2_program_decode(&cp, 225, 256, true) == GFX2_DESCRIPTOR);
    assert(gfx2_program_decode(&cp, 224, 255, true) == GFX2_DESCRIPTOR);
    assert(!gfx2_program_decode(&cp, 225, 17, true));
    assert(!gfx2_program_decode(&cp, 225, 16, true));
    uint32_t bad[] = {0, REPEAT(2), 0, REPEAT(2), 0, REPEAT(2), 0, 0,
                      0, ENDREP, 0, ENDREP, 0, ENDREP};
    draw_set_program(&set, 32, bad, 7);
    cp.set = draw_set_bytes(&set);
    assert(gfx2_program_decode(&cp, 32, 7, true) == GFX2_DESCRIPTOR);
    bad[3] = ENDREP;
    draw_set_program(&set, 32, bad, 2);
    cp.set = draw_set_bytes(&set);
    assert(gfx2_program_decode(&cp, 32, 2, true) == GFX2_DESCRIPTOR);
}

static void limits(uint8_t *state)
{
    DrawSet set;
    draw_set_reset(&set);
    draw_set_surface(&set, 1, TARGET_BASE, SIZE(12, 2), 16, SURFACE_VRAM);
    draw_set_surface(&set, 2, TARGET_BASE + 4, SIZE(4, 2), 4, 0x80000213);
    const uint32_t shader[] = {0x10000000, 0x68000000};
    draw_set_program(&set, 32, shader, 1);
    Gfx2Cp cp;
    gfx2_cp_reset(&cp, draw_set_bytes(&set));
    assert(!gfx2_cp_state(&cp, state, 0x11000020, NULL));
    assert(!gfx2_cp_state(&cp, state, SURF(0, 2), NULL));
    uint32_t args[] = {2, SIZE(3, 2)};
    assert(!gfx2_cp_dispatch(&cp, state, BANDS1 | 96, args));
    args[0] = 0;
    args[1] = SIZE(2, 2);
    assert(gfx2_cp_dispatch(&cp, state, DRAW, args) == GFX2_TRANSFER); /* Any size (ADR 0071). */
    args[1] = SIZE(3, 2);
    assert(gfx2_cp_dispatch(&cp, state, DRAW, args) == GFX2_TRANSFER);
    assert(gfx2_cp_dispatch(&cp, state, ENDB, NULL) == GFX2_STATE);
    Gfx2Rect rect = {0, 0, 1024, 1024};
    cp.expanded = 16000000;
    cp.program.charge = 2;
    assert(gfx2_draw_cost(&cp, &rect) == 4 + 2048 + 16000000ULL * 2 * 256 * 1024 / 4);
}

static void products(uint8_t *state)
{
    DrawSet set;
    int expected[256];
    draw_set_products(&set, state, expected);
    uint8_t *vram = gfx2_vram(state) + TARGET_BASE;
    draw_set_put(&set, state);
    assert(!gfx2_commit(state));
    gfx2_run_frame(state);
    gfx2_ticks(state, 20000);
    assert(!gfx2_reg(state, 0x314));
    for (int i = 0; i < 256; i++) {
        assert(vram[2 * i] + 256 * vram[2 * i + 1] == expected[i]);
        assert(vram[2048 + i] == expected[i] / 2);
    }
    assert(vram[426] == 0x1d && vram[427] == 1 && vram[2048 + 213] == 142);
}

static void download(uint8_t *state)
{
    DrawSet set;
    draw_set_reset(&set);
    draw_set_surface(&set, 1, TARGET_BASE, SIZE(12, 7), 16, SURFACE_VRAM);
    const uint32_t shader[] = {0, REPEAT(16), 0, REPEAT(16), 0xc0, 0x07f80001,
                               0, ENDREP, 0, ENDREP, 0x40, 0x68700000};
    draw_set_program(&set, 32, shader, 6);
    const uint32_t list[] = {0x11000520, BANDS1 | 96, 2, DRAW, 0, SIZE(3, 7), ENDB, 0};
    draw_set_list(&set, list, sizeof list / 4);
    draw_set_put(&set, state);
    uint8_t *vram = gfx2_vram(state) + TARGET_BASE;
    memset(vram, 0xee, 112);
    put(state, 0x374, 1);
    gfx2_ticks(state, 4);
    assert(gfx2_reg(state, 0x374) == 3 && gfx2_reg(state, 0x37c) == GFX2_TRANSFER);
    put(state, 0x374, 0);
    gfx2_put_slot(state, 0, 1, 0xc0000);
    gfx2_put_slot(state, 0, 5, 1);
    assert((gfx2_reg(state, 0x370) & 3) == 3);
    put(state, 0x374, 1);
    uint32_t token = gfx2_reg(state, 0x378);
    assert(token && gfx2_reg(state, 0x374) == 1);
    gfx2_ticks(state, 4096);
    assert(gfx2_reg(state, 0x374) == 2);
    assert(!gfx2_reg(state, 0x320) && !gfx2_reg(state, 0x324));
    for (int i = 0; i < 7; i++) {
        assert(vram[i * 16 + 12] == 0xee && vram[i * 16 + 15] == 0xee);
    }
    put(state, 0x37c, 1);
    put(state, 0x380, 84);
    assert(gfx2_write(state, JOB(0x384), token) & CONS32_BUS_REFUSED);
    put(state, 0x380, 81);
    assert(gfx2_write(state, JOB(0x384), token + 1) & CONS32_BUS_REFUSED);
    put(state, 0x384, token);
    gfx2_ticks(state, 40);
    assert(gfx2_reg(state, 0x388) == 16 && gfx2_reg(state, 0x384) == 17);
    for (int i = 0; i < 21; i++) {
        assert(gfx2_reg(state, 0x38c) == 1);
        gfx2_ticks(state, 1);
    }
    assert(!gfx2_reg(state, 0x380));
    assert(gfx2_read(state, JOB(0x38c)) & CONS32_BUS_REFUSED);
    put(state, 0x384, token);
    gfx2_ticks(state, 2);
    put(state, 0x374, 0);
    assert(!gfx2_reg(state, 0x388));
    put(state, 0x374, 1);
    gfx2_ticks(state, 4096);
    assert(gfx2_write(state, JOB(0x384), token) & CONS32_BUS_REFUSED);
    put(state, 0x374, 0);
}

static void palette(uint8_t *state)
{
    DrawSet set;
    draw_set_reset(&set);
    draw_set_surface(&set, 1, TARGET_BASE, SIZE(1024, 1), 1024, SURFACE_VRAM);
    uint8_t *vram = gfx2_vram(state) + TARGET_BASE;
    uint8_t *base = state + CONS32_PALETTE_OFFSET;
    uint32_t previous = le_read(base + 64);
    for (int i = 0; i < 256; i++) {
        le_write(vram + 4 * i, 0xff123400u | i);
    }
    const uint32_t list[] = {0x17001101, 0};
    draw_set_list(&set, list, 2);
    draw_set_put(&set, state);
    assert(!gfx2_commit(state));
    gfx2_run_frame(state);
    gfx2_ticks(state, 4096);
    assert(le_read(base + 64) == previous);
    assert(gfx2_write(state, 0xf0050040, 1) & CONS32_BUS_REFUSED);
    gfx2_ticks(state, 270000);
    assert(le_read(base) == 0 && le_read(base + 64) == 0x123400 && le_read(base + 124) == 0x12340f);
    gfx2_put_list(state, 0, 0x17000001);
    gfx2_put_list(state, 1, 0xff000000);
    assert(!gfx2_commit(state));
    gfx2_run_frame(state);
    gfx2_ticks(state, 270000);
    assert(le_read(base) == 0 && le_read(base + 64) == 0x123400);
}

void test_compute(void)
{
    loops();
    uint8_t *state = calloc(GFX2_COMPACT_BYTES, 1);
    assert(state);
    assert(cons32_devices_configure(state, GFX2_COMPACT_BYTES, CONS32_GRAPHICS_COMPACT,
                                    GFX2_MIN_INPUT, GFX2_MIN_MAP, GFX2_MIN_OUTPUT,
                                    GFX2_MIN_VRAM) == GFX2_COMPACT_BYTES);
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    limits(state);
    products(state);
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    download(state);
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    palette(state);
    free(state);
}
