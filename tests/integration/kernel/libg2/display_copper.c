/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "probe.h"

/* copper_latch (spec/abi/libg2-v1.md#palette-and-display): the Display Copper is latched within
 * 3 vertical blanks with no frame running, after the publication of a frame that runs over a
 * blank, and with interrupts off the calls are BUSY and DISPLAY_COPPER does not change. */

#define DISPLAY_COPPER GFX_REGISTER(0x09Cu)
#define DISPLAY_COPPER_STATUS GFX_REGISTER(0x0A0u)
#define COPPER_BANK(bank) ((volatile uint32_t *)(0xF0258000u + 0x2000u * (uint32_t)(bank)))
#define FOREVER 0xffffffffu
#define MOVES 48u
#define OP_FILL 0x35u
#define RASTER_SURFACE 1u

static uint32_t moves[2u * (MOVES + 9u)];

static void list(uint32_t count, uint32_t seed)
{
    for (uint32_t i = 0; i < count; i++) {
        moves[2u * i] = AEVUM_COPPER_MOVE(16u * i, AEVUM_COPPER_RASTER_RGB(i & 7u));
        moves[2u * i + 1u] = (seed * 0x0F0F0Fu + i * 0x030201u) & 0xFFFFFFu;
    }
}

/* The selection is live: enabled, effective, and its bank holds the list and its END. */
static int32_t latched(uint32_t count)
{
    uint32_t selection = *DISPLAY_COPPER;
    volatile uint32_t *bank = COPPER_BANK(selection >> 1);

    CHECK((selection & 1u) != 0 && (*DISPLAY_COPPER_STATUS & 0x103u) == selection);
    for (uint32_t i = 0; i < 2u * count; i++) {
        CHECK(bank[i] == moves[i]);
    }
    CHECK(bank[2u * count] == 0 && bank[2u * count + 1u] == 0);
    return 0;
}

static int32_t quiet(void)
{
    list(MOVES, 1u);
    WaitFrame();
    uint32_t blank = *AEVUM_VIDEO_FRAME;
    OK(g2_copper_commit(moves, MOVES));
    CHECK(*AEVUM_VIDEO_FRAME - blank <= 3u && latched(MOVES) == 0);
    list(5u, 2u);
    OK(g2_copper_commit(moves, 5u));
    return latched(5u);
}

static int32_t interrupts_off(void)
{
    uint32_t before = *DISPLAY_COPPER;

    __builtin_di();
    AevumDeviceStatus commit = g2_copper_commit(moves, 5u);
    AevumDeviceStatus disable = g2_copper_disable();
    __builtin_ei();
    if (DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PROBE, 0, 0, 0) == 1) {
        CHECK(commit == AEVUM_DEVICE_OK && disable == AEVUM_DEVICE_OK);
        CHECK(*DISPLAY_COPPER == 0 && __builtin_rdctx(7));
        return 0;
    }
    CHECK(commit == AEVUM_DEVICE_BUSY && disable == AEVUM_DEVICE_BUSY);
    CHECK(*DISPLAY_COPPER == before);
    return 0;
}

/* A frame of 24 full-page fills runs over a blank, at which the
 * selection is not latched (peripherals v14 ruling R5). */
static int32_t running(void)
{
    ProbeTransfer t = {OP_FILL, 0, RASTER_SURFACE, 0, 0, 1024u | 768u << 16, 9u, 0, 0};
    uint32_t fence = 0;

    OK(g2_slot_wait(true));
    g2_part_open();
    for (uint32_t i = 0; i < 24u; i++) {
        g2_part_add(&t);
    }
    OK(g2_part_commit(1u, &fence));
    OK(g2_frame_wait(fence, AEVUM_G2_STARTED, FOREVER));
    uint32_t published = *FRAME_PUBLISHED;
    CHECK((*GFX_STATUS & 3u) == 1u);
    list(MOVES, 3u);
    OK(g2_copper_commit(moves, MOVES));
    CHECK(*FRAME_PUBLISHED != published && latched(MOVES) == 0);
    return 0;
}

/* Lists the device would refuse are INVALID: a line past 767, a ninth move on a line, a line
 * before the last one, a bad target and more moves than a bank holds. */
static int32_t refused(void)
{
    uint32_t selection = *DISPLAY_COPPER;

    list(9u, 4u);
    moves[0] = AEVUM_COPPER_MOVE(768u, AEVUM_COPPER_RASTER_RGB(0));
    CHECK(g2_copper_commit(moves, 1u) == AEVUM_DEVICE_INVALID);
    for (uint32_t i = 0; i < 9u; i++) {
        moves[2u * i] = AEVUM_COPPER_MOVE(7u, AEVUM_COPPER_RASTER_RGB(i));
    }
    CHECK(g2_copper_commit(moves, 9u) == AEVUM_DEVICE_INVALID);
    OK(g2_copper_commit(moves, 8u));
    moves[2] = AEVUM_COPPER_MOVE(6u, AEVUM_COPPER_RASTER_RGB(1));
    CHECK(g2_copper_commit(moves, 2u) == AEVUM_DEVICE_INVALID);
    moves[2] = AEVUM_COPPER_MOVE(8u, AEVUM_COPPER_SCENE_RGB(0) + 256u);
    CHECK(g2_copper_commit(moves, 2u) == AEVUM_DEVICE_INVALID);
    CHECK(g2_copper_commit(moves, 1024u) == AEVUM_DEVICE_INVALID);
    CHECK(*DISPLAY_COPPER != selection);
    return 0;
}

int32_t probe_copper(void)
{
    int32_t result = quiet();
    if (!result) {
        result = interrupts_off();
    }
    if (!result) {
        result = running();
    }
    if (!result) {
        result = refused();
    }
    if (result) {
        return result;
    }
    OK(g2_copper_disable());
    CHECK(*DISPLAY_COPPER == 0 && (*DISPLAY_COPPER_STATUS & 3u) == 0);
    OK(g2_copper_disable());
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
