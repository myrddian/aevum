/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_GFX2_TEST_H
#define AEVUM_GFX2_TEST_H

#include "aevum_devices.h"

#include <assert.h>
#include <stdlib.h>

#define GFX2_MIN_INPUT UINT32_C(65536)
#define GFX2_MIN_MAP UINT32_C(16384)
#define GFX2_MIN_OUTPUT UINT32_C(32768)
#define GFX2_MIN_VRAM UINT32_C(16777216)
#define GFX2_MIN_BYTES UINT32_C(53096576)
#define GFX2_COMPACT_BYTES (GFX2_MIN_BYTES + AEVUM_COMPACT_PCM_BYTES)

/* A reset V2 machine with the given TRAM and VRAM sizes. */
static inline uint8_t *gfx2_machine_sized(uint32_t input, uint32_t map, uint32_t output,
                                          uint32_t vram)
{
    uint32_t bytes = aevum_devices_bytes(AEVUM_GRAPHICS_V2, input, map, output, vram);
    assert(bytes != 0);
    uint8_t *state = calloc(bytes, 1);
    assert(state != NULL);
    uint32_t configured =
        aevum_devices_configure(state, bytes, AEVUM_GRAPHICS_V2, input, map, output, vram);
    assert(configured == bytes);
    aevum_devices_reset(state, AEVUM_RAM_BYTES);
    return state;
}

/* A reset V2 machine with the guaranteed minimum sizes. */
static inline uint8_t *gfx2_machine(void)
{
    assert(aevum_devices_bytes(AEVUM_GRAPHICS_V2, GFX2_MIN_INPUT, GFX2_MIN_MAP, GFX2_MIN_OUTPUT,
                                GFX2_MIN_VRAM) == GFX2_MIN_BYTES);
    return gfx2_machine_sized(GFX2_MIN_INPUT, GFX2_MIN_MAP, GFX2_MIN_OUTPUT, GFX2_MIN_VRAM);
}

static inline uint32_t gfx2_le(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 |
           (uint32_t)bytes[3] << 24;
}

static inline void gfx2_le_put(uint8_t *bytes, uint32_t value)
{
    for (uint32_t lane = 0; lane < 4; lane++) {
        bytes[lane] = (uint8_t)(value >> (8 * lane));
    }
}

/* Ends a test on a machine the model reached: its device array must pass the payload rules
 * (snapshot format v19, Restore) before it is freed. A macro, so a failure names the test. */
#define gfx2_free(state)                                                                          \
    do {                                                                                          \
        assert(aevum_devices_valid(state) == 1);                                                 \
        free(state);                                                                              \
    } while (0)

/* Payload v11 word blocks: video words, extension words and Graphics V2 words. */
static inline uint8_t *gfx2_video_word(uint8_t *state, uint32_t word)
{
    return state + AEVUM_V2_VIDEO_OFFSET + 4 * word;
}

static inline uint8_t *gfx2_extension_word(uint8_t *state, uint32_t word)
{
    return state + AEVUM_V2_EXTENSION_OFFSET + 4 * word;
}

static inline uint8_t *gfx2_gfx_word(uint8_t *state, uint32_t word)
{
    return state + AEVUM_V2_GFX_WORDS_OFFSET + 4 * word;
}

static inline uint8_t *gfx2_vram(uint8_t *state)
{
    return state + AEVUM_DEVICE_V2_BASE_BYTES + GFX2_MIN_INPUT + GFX2_MIN_MAP +
           2 * GFX2_MIN_OUTPUT;
}

/* One bus access in the given profile. The graphics window takes its one wait edge. */
static inline uint64_t gfx2_bus(uint8_t *state, uint32_t command, uint32_t address, uint32_t data,
                                uint32_t lanes, uint32_t profile)
{
    if (address < AEVUM_GFX_BASE) {
        return aevum_devices_bus_profile(state, command, address, data, lanes, profile);
    }
    return aevum_video_bus_profile(state, command, address, data, lanes, 1, profile);
}

static inline uint64_t gfx2_read(uint8_t *state, uint32_t address)
{
    return gfx2_bus(state, AEVUM_BUS_READ, address, 0, 15, AEVUM_BUS_PROFILE_V5_1);
}

static inline uint64_t gfx2_write(uint8_t *state, uint32_t address, uint32_t data)
{
    return gfx2_bus(state, AEVUM_BUS_WRITE, address, data, 15, AEVUM_BUS_PROFILE_V5_1);
}

static inline uint64_t gfx2_refusal(uint32_t kind)
{
    return AEVUM_BUS_READY | AEVUM_BUS_REFUSED | ((uint64_t)kind << AEVUM_BUS_REFUSAL_SHIFT);
}

#define GFX2_ERROR (AEVUM_BUS_READY | AEVUM_BUS_ERROR)

#define GFX2_PAGE UINT32_C(0xf005c000)
#define GFX2_LIST_BANK UINT32_C(0xf0264000)
#define GFX2_DESCRIPTOR_BANK UINT32_C(0xf0260000)
#define GFX2_IRQ_PENDING UINT32_C(0xf005a000)
#define GFX2_VBLANK_EDGES UINT32_C(266667)
#define GFX2_COPY_EDGES UINT32_C(5120)

static inline uint32_t gfx2_reg(uint8_t *state, uint32_t offset)
{
    uint64_t reply = gfx2_read(state, GFX2_PAGE + offset);
    assert((reply & ~UINT64_C(0xffffffff)) == AEVUM_BUS_READY);
    return (uint32_t)reply;
}

static inline void gfx2_ticks(uint8_t *state, uint32_t edges)
{
    for (uint32_t edge = 0; edge < edges; edge++) {
        aevum_devices_tick(state);
    }
}

/* The commit state, GFX_STATUS bits 5:4, and the frame state, bits 1:0. */
static inline uint32_t gfx2_commit_state(uint8_t *state)
{
    return (gfx2_reg(state, 0x308) >> 4) & 3;
}

static inline uint32_t gfx2_frame_state(uint8_t *state)
{
    return gfx2_reg(state, 0x308) & 3;
}

/* The edges until the next vertical blank: a tick count that ends on a vertical-blank edge. */
static inline uint32_t gfx2_edges_to_vblank(const uint8_t *state)
{
    uint32_t accumulator = gfx2_le(state + AEVUM_V2_VIDEO_OFFSET + 4 * 25);
    return (16000000 - accumulator + 59) / 60;
}

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
