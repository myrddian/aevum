/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_draw_test.h"

#include "../../hardware/devices/gfx2_transfer.h"
#include "../../hardware/devices/tick_window.h"

static uint8_t *compact_machine(void)
{
    uint8_t *state = calloc(GFX2_COMPACT_BYTES, 1);
    assert(state != NULL);
    assert(cons32_devices_configure(state, GFX2_COMPACT_BYTES, CONS32_GRAPHICS_COMPACT,
                                    GFX2_MIN_INPUT, GFX2_MIN_MAP, GFX2_MIN_OUTPUT,
                                    GFX2_MIN_VRAM) == GFX2_COMPACT_BYTES);
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    assert(gfx2_reg(state, 0x308) == 0x400);
    return state;
}

static void compact_metadata(void)
{
    uint8_t *state = compact_machine();
    assert(gfx2_write(state, GFX2_PAGE + 0x304, 0) == CONS32_BUS_READY);
    gfx2_ticks(state, gfx2_edges_to_vblank(state));
    assert(!gfx2_reg(state, 0x320)); /* No replay before the first good list. */
    put_frame_flags(state, 3);
    assert(gfx2_commit(state) == GFX2_DESCRIPTOR);
    gfx2_put_slot(state, 0, 5, 0);
    gfx2_put_slot(state, 0, 1, 3);
    assert(gfx2_commit(state) == GFX2_DESCRIPTOR);
    gfx2_put_slot(state, 0, 1, GFX2_MIN_VRAM - 4);
    assert(gfx2_commit(state) == GFX2_BOUNDS);
    gfx2_put_slot(state, 0, 1, 4);
    gfx2_put_slot(state, 0, 5, 1);
    assert(gfx2_commit(state) == GFX2_BOUNDS);
    gfx2_put_slot(state, 0, 1, GFX2_RASTER_PAGE_BYTES);
    put_surface(state, 31, 0, SIZE(4, 1), 4, SURFACE_ROLE(2));
    assert(gfx2_commit(state) == GFX2_DESCRIPTOR);
    assert(gfx2_reg(state, 0x330) == 5 && !gfx2_reg(state, 0x320));
    assert(!(gfx2_reg(state, 0x308) & 0x200));

    /* Inert scene words may hold arbitrary values. A front raster is valid. */
    gfx2_put_slot(state, 31, 3, SURFACE_ROLE(3));
    for (uint32_t word = 2; word <= 4; word++) {
        gfx2_put_slot(state, 0, word, UINT32_MAX);
    }
    assert(gfx2_commit(state) == 0);
    assert(gfx2_reg(state, 0x320) == 1);
    assert(gfx2_frame_state(state) == GFX2_FRAME_COMPLETE);
    free(state);
}

static void inline_failure(void)
{
    uint8_t *state = compact_machine();
    put_surface(state, 1, TARGET_BASE, SIZE(4, 1), 4, SURFACE_VRAM);
    const Transfer fill = {FILL, 0, 1, 0, 0, SIZE(4, 1), 0xa5, 0};
    put_transfer_at(state, 0, 32, &fill);
    gfx2_put_list(state, 1, 0x31000021); /* STORE, even with an empty descriptor. */
    assert(gfx2_commit(state) == 0 && gfx2_commit_state(state) == GFX2_COMMIT_PENDING);
    assert(!gfx2_reg(state, 0x320) && !gfx2_vram(state)[TARGET_BASE]);
    gfx2_run_frame(state);
    assert(gfx2_frame_state(state) == GFX2_FRAME_RUNNING);
    assert(gfx2_reg(state, 0x320) == 1 && !gfx2_vram(state)[TARGET_BASE]);
    assert(gfx2_reg(state, 0x304) == 3); /* ONCE parks the next launch. */
    gfx2_put_list(state, 1, 0);          /* Younger submission cannot alter the run. */
    assert(gfx2_write(state, GFX2_PAGE + 0x30c, 1) == CONS32_BUS_READY);
    gfx2_ticks(state, 1);
    assert(gfx2_le(gfx2_vram(state) + TARGET_BASE) == 0xa5a5a5a5);
    assert(gfx2_commit_state(state) == GFX2_COMMIT_VALIDATING);
    gfx2_ticks(state, GFX2_COPY_EDGES);
    assert(gfx2_reg(state, 0x314) == RESULT(GFX2_TRANSFER, 1));
    assert(gfx2_reg(state, 0x308) == 0x630);
    assert(gfx2_reg(state, 0x310) == 2 && gfx2_reg(state, 0x31c) == 1);
    assert(gfx2_reg(state, 0x330) == 1 && gfx2_reg(state, 0x304) == 1);
    gfx2_ticks(state, gfx2_edges_to_vblank(state));
    assert(!gfx2_reg(state, 0x324) && !gfx2_reg(state, 0x33c));
    assert(gfx2_write(state, GFX2_PAGE + 0xb0, 1) == CONS32_BUS_READY);
    assert(gfx2_reg(state, 0x308) == 0x400);

    /* The recovered walker decodes a skipped STORE but does not execute it. */
    gfx2_put_list(state, 0, 0x06000021);
    gfx2_put_list(state, 1, 0x31000021);
    assert(gfx2_commit(state) == 0);
    gfx2_run_frame(state);
    gfx2_ticks(state, 64);
    assert(gfx2_frame_state(state) == GFX2_FRAME_COMPLETE);
    gfx2_put_list(state, 0, 0xff000000);
    assert(gfx2_commit(state) == 0);
    gfx2_run_frame(state);
    gfx2_ticks(state, 64);
    assert(gfx2_reg(state, 0x314) == GFX2_ENCODING);
    assert(gfx2_reg(state, 0x308) == 0x632);
    gfx2_ticks(state, gfx2_edges_to_vblank(state));
    assert(gfx2_reg(state, 0x324) == 1 && gfx2_reg(state, 0x33c) == 3);
    assert(gfx2_reg(state, 0x31c) == 4 && gfx2_reg(state, 0x308) == 0x630);
    free(state);
}

static void page_wait(void)
{
    uint8_t *state = compact_machine();
    put_frame_flags(state, 0x11);
    put_surface(state, 1, 0, SIZE(4, 1), 4, SURFACE_ROLE(1));
    const Transfer fill = {FILL, 0, 1, 0, 0, SIZE(4, 1), 0x5a, 0};
    put_transfer_at(state, 0, 32, &fill);
    assert(gfx2_commit(state) == 0);
    gfx2_run_frame(state);
    gfx2_ticks(state, 24);
    assert(gfx2_frame_state(state) == GFX2_FRAME_COMPLETE);
    assert(gfx2_vram(state)[GFX2_RASTER_PAGE_BYTES] == 0x5a);
    gfx2_put_slot(state, 32, 7, 0x6b);
    assert(gfx2_write(state, GFX2_PAGE + 0x30c, 1) == CONS32_BUS_READY);
    /* Skip quiet spans during inheritance and metadata, checking against
     * the ordinary guest ticks on an independent machine. */
    uint8_t *copy = malloc(GFX2_COMPACT_BYTES);
    assert(copy != NULL);
    memcpy(copy, state, GFX2_COMPACT_BYTES);
    gfx2_ticks(copy, 4096);
    for (uint32_t left = 4096; left > 0;) {
        uint32_t quiet = device_quiet_edges(state);
        if (quiet) {
            uint32_t edges = quiet < left ? quiet : left;
            device_advance_quiet(state, edges);
            left -= edges;
        } else {
            gfx2_ticks(state, 1);
            left--;
        }
    }
    assert(memcmp(state, copy, GFX2_COMPACT_BYTES) == 0);
    free(copy);
    assert(gfx2_commit_state(state) == GFX2_COMMIT_PENDING);
    gfx2_run_frame(state);
    gfx2_ticks(state, 24);
    assert(gfx2_word(state, GFX2_WAIT_PAGE) && !gfx2_vram(state)[0]);
    gfx2_ticks(state, gfx2_edges_to_vblank(state));
    assert(gfx2_reg(state, 0x33c) == 1 && (gfx2_reg(state, 0x308) & 0x1000));
    gfx2_ticks(state, 24);
    assert(!gfx2_word(state, GFX2_WAIT_PAGE) && gfx2_vram(state)[0] == 0x6b);
    assert(gfx2_vram(state)[GFX2_RASTER_PAGE_BYTES] == 0x5a);
    gfx2_ticks(state, gfx2_edges_to_vblank(state));
    assert(gfx2_reg(state, 0x33c) == 2 && !(gfx2_reg(state, 0x308) & 0x1000));
    free(state);
}

static void compact_bands(void)
{
    uint8_t *state = compact_machine();
    DrawSet set;
    draw_set_reset(&set);
    const uint32_t list[] = {PROG_BACKDROP, BANDS1, 3, DRAW, 0, SIZE(16, 8), ENDB, 0};
    draw_set_list(&set, list, 8);
    draw_set_put(&set, state);
    assert(gfx2_commit(state) == 0);
    gfx2_run_frame(state);
    gfx2_ticks(state, 4096);
    assert(gfx2_frame_state(state) == GFX2_FRAME_COMPLETE);
    for (uint32_t i = 0; i < 128; i++) {
        assert(gfx2_vram(state)[TARGET_BASE + i] == 7);
    }
    assert(!gfx2_reg(state, 0x318) && !gfx2_reg(state, 0x328) && !gfx2_reg(state, 0x32c));
    free(state);
}

static void compact_directory(void)
{
    uint8_t *state = compact_machine();
    Gfx2Cp cp = {.memory = state, .fill_limit = 256};
    assert(cons32_gfx_cache_ways(state) == 2 && !cons32_gfx_set_cache_ways(state, 1));
    gfx2_cache_read(&cp, GFX2_SPACE_INPUT, 127, 2);
    gfx2_cache_read(&cp, GFX2_SPACE_MAP, 128, 2);
    assert(gfx2_word(state, GFX2_CACHE_FILLS) == 2);
    gfx2_cache_invalidate(state, 0, 4);
    gfx2_cache_read(&cp, GFX2_SPACE_INPUT, 127, 2);
    assert(gfx2_word(state, GFX2_CACHE_FILLS) == 3);
    gfx2_cache_read(&cp, GFX2_SPACE_MAP, 32768, 2);
    gfx2_cache_read(&cp, GFX2_SPACE_INPUT, 0, 1);
    gfx2_cache_read(&cp, GFX2_SPACE_INPUT, 65536, 1);
    gfx2_cache_read(&cp, GFX2_SPACE_INPUT, 128, 1);
    assert(gfx2_word(state, GFX2_CACHE_FILLS) == 5);
    gfx2_cache_claim(state, 1, 1);
    gfx2_cache_claim(state, 32768, 4);
    gfx2_cache_read(&cp, GFX2_SPACE_MAP, 128, 1);
    gfx2_cache_read(&cp, GFX2_SPACE_INPUT, 128, 1);
    assert(gfx2_word(state, GFX2_CACHE_FILLS) == 7 && gfx2_cache_valid(state));
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    gfx2_cache_read(&cp, GFX2_SPACE_MAP, 128, 1);
    gfx2_cache_read(&cp, GFX2_SPACE_INPUT, 128, 1);
    assert(gfx2_word(state, GFX2_CACHE_FILLS) == 1);
    free(state);
}

static void copper_prefix(void)
{
    uint8_t *state = compact_machine();
    uint32_t bank = 0xf0258000;
    gfx2_bank_put(state, bank, 0x80040001); /* Palette 0, line 1. */
    gfx2_bank_put(state, bank + 4, 0x112233);
    gfx2_bank_put(state, bank + 8, 0x80000002); /* Retired scene move. */
    assert(gfx2_write(state, GFX2_PAGE + 0x09c, 1) == CONS32_BUS_READY);
    gfx2_ticks(state, gfx2_edges_to_vblank(state));
    assert(gfx2_reg(state, 0x0a0) == 0x10100);
    gfx2_bank_put(state, bank + 4, 0x445566); /* Already unlocked, prefix retained. */
    uint32_t capacity = 3 * 1024 * 768;
    uint8_t *rgb = malloc(capacity);
    assert(rgb != NULL);
    uint32_t width, height;
    assert(cons32_video_compose(state, rgb, capacity, &width, &height) == 1);
    assert(width == 640 && height == 480);
    assert(rgb[0] == 0 && rgb[3 * width] == 0x11 && rgb[3 * width + 2] == 0x33);
    gfx2_bank_put(state, bank + 8, 0);
    gfx2_ticks(state, gfx2_edges_to_vblank(state));
    assert(gfx2_reg(state, 0x0a0) == 1);
    assert(gfx2_write(state, bank, 0) == gfx2_refusal(6));
    assert(cons32_video_compose(state, rgb, capacity, &width, &height) == 1);
    assert(rgb[3 * width] == 0x44 && rgb[3 * width + 2] == 0x66);
    free(rgb);
    free(state);
}

/* Build 51 performance controls in archive/research/mister-emulator-alignment.md.
 * The no-scan service estimate is checked separately from display cadence. */
static uint32_t time_draw(bool gradient)
{
    uint8_t *state = compact_machine();
    DrawSet set;
    draw_set_reset(&set);
    draw_set_surface(&set, 1, TARGET_BASE, SIZE(640, 480), 640, SURFACE_VRAM);
    const uint32_t words[] = {0, gradient ? 21u << 26 : 23u << 26, 0, 23u << 26};
    draw_set_program(&set, 32, words, gradient ? 2 : 1);
    uint32_t program = gradient ? PROG_BACKDROP : 0x11000020;
    const uint32_t list[] = {program, BANDS1, 51, 0x04000001, DRAW, 0, SIZE(640, 480),
                             0x05000000, ENDB, 0};
    draw_set_list(&set, list, 10);
    draw_set_put(&set, state);
    assert(gfx2_commit(state) == 0);
    gfx2_run_frame(state);
    uint32_t ticks = 0;
    while (ticks < 30000 && gfx2_word(state, GFX2_FRAME_STATE) == GFX2_FRAME_RUNNING) {
        gfx2_ticks(state, 1);
        ticks++;
    }
    assert(gfx2_frame_state(state) == GFX2_FRAME_COMPLETE);
    assert(gfx2_vram(state)[TARGET_BASE + 640 * 480 - 1] == (gradient ? 127 : 0));
    free(state);
    return ticks * 4;
}

static void compact_blitter(void)
{
    uint8_t *state = compact_machine();
    Gfx2Cp cp = {.memory = state};
    Gfx2Transfer t = {0};
    VideoBlit *b = &t.blit;
    uint64_t bytes = 0;
    t.source.space = t.destination.space = GFX2_SPACE_VRAM;
    b->operation = VIDEO_BLIT_COPY;
    b->source.stride = 960;
    b->destination.stride = 640;
    b->destination.offset = 0x300000 + 56 * 640;
    b->width = 640;
    b->height = 384;
    /* RTL's 640 x 384 replay excludes the six issue words and INIT here. */
    for (uint32_t x = 80; x < 84; x++) {
        b->source.offset = 0x400000 + 2 * x;
        uint32_t ticks = gfx2_compact_blit_ticks(&cp, &t, &bytes);
        assert(4 * ticks == (x == 80 ? 167808 : 168576));
        assert(bytes == 2304 * 128 + 30720 * 8);
    }

    b->source.offset = 0x400000;
    b->operation = VIDEO_BLIT_COLOR_KEY;
    b->width = 17;
    b->height = 1;
    b->mode = 1;
    memset(gfx2_vram(state) + b->source.offset, 0, 17);
    assert(gfx2_compact_blit_ticks(&cp, &t, &bytes) == 8 && bytes == 128);
    gfx2_vram(state)[b->source.offset + 8] = 1;
    assert(gfx2_compact_blit_ticks(&cp, &t, &bytes) == 14 && bytes == 264);
    b->operation = VIDEO_BLIT_FILL;
    assert(gfx2_compact_blit_ticks(&cp, &t, &bytes) == 10 && bytes == 152);
    free(state);
}

static void compact_service(void)
{
    uint32_t solid = time_draw(false);
    uint32_t ramp = time_draw(true);
    assert(solid == ramp && solid > 80000 && solid < 95000); /* RTL control 87,100. */
    assert(gfx2_compact_write_ticks(0, 640, 640, 480) == 19200);
    assert(gfx2_compact_write_ticks(7, 8, 2, 2) == 2);

    uint8_t *state = compact_machine();
    put_surface(state, 1, 0x400000, SIZE(480, 448), 480, SURFACE_VRAM);
    put_surface(state, 2, 0x2e2850, SIZE(480, 448), 640, SURFACE_VRAM);
    const Transfer copy = {COPY, 1, 2, 0, 0, SIZE(480, 448), 0, 0};
    put_transfer_at(state, 0, 32, &copy);
    assert(gfx2_commit(state) == 0);
    gfx2_run_frame(state);
    gfx2_ticks(state, 1);
    uint32_t clocks = 4 * gfx2_word(state, GFX2_FRAME_REMAINING);
    /* 26,880 destination beats, 1,680 source sectors and 448 row setups. */
    assert(clocks >= 140784 && clocks <= 140804);
    free(state);
}

void test_gfx2_compact(void)
{
    compact_service();
    compact_blitter();
    compact_metadata();
    inline_failure();
    page_wait();
    compact_bands();
    compact_directory();
    copper_prefix();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
