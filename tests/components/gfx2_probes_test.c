/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_draw_test.h"
#include "../../hardware/devices/gfx2_pp.h"

#include "../../hardware/devices/gfx2_internal.h"

#include <stdio.h>

/* The fixture comes from the compact RTL port, independent of the C model. */
static void check_probe(uint8_t *state, const char *line)
{
    unsigned address, command, lanes, data, selected, edges, reason, fault, value;
    int count = sscanf(line, "%x,%u,%x,%x,%u,%u,%u,%u,%x", &address, &command, &lanes, &data,
                       &selected, &edges, &reason, &fault, &value);
    assert(count >= 5);
    uint32_t duration = compact_graphics_edges(address);
    assert((duration != 0) == selected);
    if (!selected) {
        return;
    }
    assert(count >= 8 && duration == edges);
    uint64_t reply;
    if (address < CONS32_MMIO_END) {
        reply = cons32_devices_bus_profile(state, command, address, data, lanes, CONS32_BUS_PROFILE_V5_1);
    } else {
        if (edges == 3) {
            assert(cons32_video_bus_profile(state, command, address, data, lanes, 0,
                                            CONS32_BUS_PROFILE_V5_1) == 0);
        }
        reply = cons32_video_bus_profile(state, command, address, data, lanes, edges - 2,
                                         CONS32_BUS_PROFILE_V5_1);
    }
    assert(reply & CONS32_BUS_READY);
    assert(!!(reply & CONS32_BUS_ERROR) == fault);
    if (!fault) {
        assert(!!(reply & CONS32_BUS_REFUSED) == (reason != 0));
        assert((reply >> CONS32_BUS_REFUSAL_SHIFT) == reason);
    }
    if (count == 9) {
        assert((uint32_t)reply == value);
    }
}

/* Render into role-zero VRAM and sample that exact allocation through a second
 * descriptor. No CPU upload, explicit LOAD, STORE or display overlay. */
static void render_to_texture(uint8_t *state)
{
    DrawSet set;
    draw_set_reset(&set);
    draw_set_surface(&set, 2, TARGET_BASE, SIZE(16, 8), 16, 0x80000213);
    draw_set_surface(&set, 3, 0, SIZE(16, 8), 640, SURFACE_ROLE(1));
    const uint32_t sample[] = {GFX2_FETCH(GFX2_FOP_TEX, 0, GFX2_CM_LIN, 0, 0, 0, 0), 0,
                               0, GFX2_ALU(GFX2_AOP_OUT, 0, 0, 0)};
    draw_set_program(&set, 36, sample, 2);
    const uint32_t accent[] = {0, 0x4c08002a, 0, 0x5c000000};
    draw_set_program(&set, 37, accent, 2);
    const uint32_t list[] = {PROG_BACKDROP, BANDS1, 3, DRAW, 0, SIZE(16, 8),
                             0x11000125, DRAW, XY(3, 2), SIZE(6, 4), PROG_BACKDROP, ENDB, FENCE,
                             SURF(0, 2), 0x11000124, 0x22010003, 4, DRAW, 0, SIZE(16, 8), ENDB, 0};
    draw_set_list(&set, list, sizeof list / sizeof list[0]);
    put_frame_flags(state, 0x11);
    draw_set_put(&set, state);
    assert(gfx2_commit(state) == 0);
    gfx2_run_frame(state);
    gfx2_ticks(state, 8192);
    assert(gfx2_frame_state(state) == GFX2_FRAME_COMPLETE);
    assert(gfx2_reg(state, 0x314) == 0);
    assert(gfx2_word(state, GFX2_CACHE_FILLS) > 0);
    for (uint32_t y = 0; y < 8; y++) {
        for (uint32_t x = 0; x < 16; x++) {
            uint8_t expected = x >= 3 && x < 9 && y >= 2 && y < 6 ? 42 : 7;
            assert(gfx2_vram(state)[TARGET_BASE + 16 * y + x] == expected);
            assert(gfx2_vram(state)[0xc0000 + 640 * y + x] == expected);
        }
        assert(gfx2_vram(state)[0xc0000 + 640 * y + 16] == 0);
    }
    assert(!(gfx2_reg(state, 0x308) & 0x1000));
    gfx2_ticks(state, gfx2_edges_to_vblank(state));
    assert(gfx2_reg(state, 0x308) & 0x1000);

    /* A later list moves the retained image to (20, 10) on the other page. */
    const uint32_t move[] = {SURF(0, 2), 0x11000124, 0x22010003, 4, DRAW, 0, SIZE(16, 8), ENDB, 0};
    uint32_t next = 640 * 10 + 20;
    set.slot[3][0] = next;
    draw_set_list(&set, move, sizeof move / sizeof move[0]);
    draw_set_put(&set, state);
    assert(gfx2_commit(state) == 0);
    gfx2_run_frame(state);
    gfx2_ticks(state, 8192);
    assert(gfx2_frame_state(state) == GFX2_FRAME_COMPLETE);
    assert(gfx2_reg(state, 0x314) == 0);
    for (uint32_t y = 0; y < 8; y++) {
        uint8_t *row = gfx2_vram(state) + next + 640 * y;
        assert(memcmp(row, gfx2_vram(state) + 0xc0000 + 640 * y, 16) == 0);
        assert(row[-1] == 0 && row[16] == 0);
    }
    gfx2_ticks(state, gfx2_edges_to_vblank(state));
    assert(!(gfx2_reg(state, 0x308) & 0x1000));
    assert(gfx2_reg(state, 0x324) == 2);
}

void test_compact_probes(void)
{
    uint8_t *state = calloc(GFX2_COMPACT_BYTES, 1);
    assert(state != NULL);
    assert(cons32_devices_configure(state, GFX2_COMPACT_BYTES, CONS32_GRAPHICS_COMPACT,
                                    GFX2_MIN_INPUT, GFX2_MIN_MAP, GFX2_MIN_OUTPUT,
                                    GFX2_MIN_VRAM) == GFX2_COMPACT_BYTES);
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    FILE *file = fopen("fpga/test/compact/mister-compact-probes.csv", "r");
    assert(file != NULL);
    char line[160];
    assert(fgets(line, sizeof line, file) != NULL);
    unsigned count = 0;
    while (fgets(line, sizeof line, file) != NULL) {
        check_probe(state, line);
        count++;
    }
    assert(count == 54 && !ferror(file));
    fclose(file);
    uint32_t value;
    assert(!cons32_video_peek(state, 0x080, &value));
    assert(!cons32_video_peek(state, 0x0f8, &value));
    assert(gfx2_read(state, 0xf005e018) == (CONS32_BUS_READY | 8 | 16));
    assert(gfx2_read(state, 0xf0055000) == (CONS32_BUS_READY | CONS32_BUS_ERROR));
    /* The board has the I/O adapter (peripherals v15, Presence), and its holes answer ERROR. */
    assert(gfx2_read(state, 0xf0054210) == CONS32_BUS_READY);
    assert(gfx2_read(state, 0xf0054224) == CONS32_BUS_READY);
    assert(gfx2_read(state, 0xf0054230) == (CONS32_BUS_READY | CONS32_BUS_ERROR));
    assert(cons32_adapter_mount(state, 1, 8, 0) && cons32_adapter_mount(state, 1, 0, 0));
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    render_to_texture(state);
    free(state);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
