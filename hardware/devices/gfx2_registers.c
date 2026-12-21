/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_internal.h"

#include "video_extension_internal.h"

/* The Graphics V2 register page F005C300-F005C3FF (peripherals v14). Offsets are from F005C000.
 * Every register takes aligned full-word accesses. */
#define GFX_VERSION_REG UINT32_C(0x300)
#define GFX_CONTROL_REG UINT32_C(0x304)
#define GFX_STATUS_REG UINT32_C(0x308)
#define COMMIT_REG UINT32_C(0x30c)
#define COUNTERS_BASE UINT32_C(0x310)
#define COUNTERS_END UINT32_C(0x338)
#define PUBLISHED_COMMIT_REG UINT32_C(0x33c)
#define UPLOAD_BASE UINT32_C(0x340)
#define UPLOAD_END UINT32_C(0x358)
#define UPLOAD_CONTROL_REG UINT32_C(0x348)
#define SIZES_BASE UINT32_C(0x360)
#define SIZES_END UINT32_C(0x370)
#define GFX_VERSION UINT32_C(2)

static bool register_mapped(uint32_t offset)
{
    return (offset & 3u) == 0 &&
           ((offset >= GFX_VERSION_REG && offset < COUNTERS_END) ||
            offset == PUBLISHED_COMMIT_REG || (offset >= UPLOAD_BASE && offset < UPLOAD_END) ||
            (offset >= SIZES_BASE && offset < SIZES_END));
}

bool compact_retired(uint32_t address)
{
    return (address >= 0xf0059000 && address < 0xf005a000) ||
           (address >= 0xf005c080 && address < 0xf005c090) ||
           (address >= 0xf005c0f0 && address < 0xf005c0f8) ||
           (address >= 0xf005c200 && address < 0xf005c2fc) ||
           (address >= 0xf005e800 && address < 0xf005ed20) ||
           (address >= 0xf0252000 && address < 0xf0252400) ||
           (address >= 0xf0254000 && address < 0xf0258000) ||
           (address >= 0xf02a0000 && address < 0xf02ac000) ||
           (address >= 0xf02b0000 && address < 0xf02b8000);
}

/* Port edges through READY in the absence of backpressure, excluding upstream waits. */
uint32_t compact_graphics_edges(uint32_t address)
{
    if ((address >= 0xf0050000 && address < 0xf0050400) ||
        (address >= 0xf0258000 && address < 0xf025c000) ||
        (address >= 0xf0260000 && address < 0xf0265000)) {
        return 3;
    }
    uint32_t offset = address - CONS32_VIDEO_BASE;
    if (compact_retired(address) || (address >= 0xf0270000 && address < 0xf0280000) ||
        (offset >= 0x370 && offset < 0x390 && !(offset & 3u)) || register_mapped(offset) ||
        offset == 8 || offset == 0x10 ||
        offset == VIDEO_DISPLAY_COPPER_REG || offset == VIDEO_DISPLAY_COPPER_STATUS_REG ||
        offset == VIDEO_GRAPHICS_RELEASE_REG) {
        return 2;
    }
    return 0;
}

/* GFX_CONTROL keeps STOP and ONCE. Bit 2 acknowledges a device LOST and bit 3, which only the
 * emulator has, raises one, so software can test its recovery (ADR 0070 prototype). Neither is
 * kept; the acknowledgement wins when both are written. The model has no severe fault of its
 * own, so LOST changes nothing else. */
static uint64_t control_write(uint8_t *state, uint32_t data)
{
    uint32_t strobes = GFX2_CONTROL_LOST_ACK | GFX2_CONTROL_LOST_TEST;

    if (data & ~(GFX2_CONTROL_STOP | GFX2_CONTROL_ONCE | strobes)) {
        return BUS_REFUSAL(VALUE);
    }
    if (data & strobes) {
        gfx2_word_write(state, GFX2_LOST, (data & GFX2_CONTROL_LOST_ACK) == 0);
    }
    gfx2_word_write(state, GFX2_CONTROL, data & ~strobes);
    return CONS32_BUS_READY;
}

static uint32_t status(const uint8_t *state)
{
    return gfx2_word(state, GFX2_FRAME_STATE) | gfx2_word(state, GFX2_COMMIT_STATE) << 4 |
           gfx2_word(state, GFX2_DEFERRED) << 8 | gfx2_word(state, GFX2_LOST) << 11 |
           gfx2_word(state, GFX2_RASTER_FRONT) << 12 |
           (graphics_is_compact(state) ? 0x400u | gfx2_word(state, GFX2_LIST_ERROR) << 9
                                       : gfx2_word(state, GFX2_SCENE_FRONT) << 13);
}

static uint64_t register_read(const uint8_t *state, uint32_t offset)
{
    switch (offset) {
    case GFX_VERSION_REG:
        return CONS32_BUS_READY | GFX_VERSION;
    case GFX_CONTROL_REG:
        return CONS32_BUS_READY | gfx2_word(state, GFX2_CONTROL);
    case GFX_STATUS_REG:
        return CONS32_BUS_READY | status(state);
    case PUBLISHED_COMMIT_REG:
        return CONS32_BUS_READY | gfx2_word(state, GFX2_PUBLISHED_COMMIT);
    case COMMIT_REG:
        return BUS_REFUSAL(DIRECTION);
    }
    if (offset >= UPLOAD_BASE && offset < UPLOAD_END) {
        return CONS32_BUS_READY | gfx2_upload_read(state, offset);
    }
    if (offset >= SIZES_BASE) {
        return CONS32_BUS_READY | reg_read(state, TRAM_INPUT_BYTES + (offset - SIZES_BASE) / 4);
    }
    if (graphics_is_compact(state) && (offset == 0x318 || offset == 0x328 || offset == 0x32c)) {
        return CONS32_BUS_READY;
    }
    /* COMMIT_SEQ to UPLOAD_REFUSALS hold Graphics V2 words 6 to 15 in register order. */
    return CONS32_BUS_READY | gfx2_word(state, GFX2_COMMIT_SEQ + (offset - COUNTERS_BASE) / 4);
}

/* A side-effect-free read for host inspection: false for COMMIT and unmapped offsets. */
bool gfx2_register_peek(const uint8_t *state, uint32_t offset, uint32_t *value)
{
    if (graphics_is_compact(state) && offset >= 0x370 && offset < 0x38c && !(offset & 3u)) {
        *value = gfx2_job_read(state, offset);
        return true;
    }
    if (!register_mapped(offset) || offset == COMMIT_REG || offset == UPLOAD_CONTROL_REG) {
        return false;
    }
    *value = (uint32_t)register_read(state, offset);
    return true;
}

uint64_t gfx2_register_access(uint8_t *state, uint32_t offset, bool write, uint32_t data,
                              uint32_t lanes)
{
    if (graphics_is_compact(state) && offset >= 0x370 && offset < 0x390 && !(offset & 3u)) {
        return lanes == 15 ? gfx2_compute_io(state, offset, write, data) : BUS_REFUSAL(WIDTH);
    }
    if (!register_mapped(offset)) {
        return BUS_FAILURE;
    }
    if (offset >= UPLOAD_BASE && offset < UPLOAD_END) {
        return gfx2_upload_register(state, offset, write, data, lanes);
    }
    if (lanes != 15) {
        return BUS_REFUSAL(WIDTH);
    }
    if (!write) {
        return register_read(state, offset);
    }
    if (offset == COMMIT_REG) {
        return gfx2_commit_write(state, data);
    }
    if (offset != GFX_CONTROL_REG) {
        return BUS_REFUSAL(DIRECTION);
    }
    return control_write(state, data);
}

/* The V1 registers peripherals v14 keeps. Every other V1 offset below 300 is retired. */
bool gfx2_v1_register_kept(const uint8_t *state, uint32_t offset)
{
    if (graphics_is_compact(state)) {
        return offset == 0x008 || offset == 0x010 || offset == VIDEO_DISPLAY_COPPER_REG ||
               offset == VIDEO_DISPLAY_COPPER_STATUS_REG || offset == VIDEO_GRAPHICS_RELEASE_REG;
    }
    return offset == 0x008 || offset == 0x010 || (offset >= 0x080 && offset <= 0x090) ||
           offset == VIDEO_DISPLAY_COPPER_REG || offset == VIDEO_DISPLAY_COPPER_STATUS_REG ||
           offset == VIDEO_GRAPHICS_RELEASE_REG || (offset >= 0x0f0 && offset <= 0x0f8) ||
           (offset >= 0x200 && offset < GFX2_PAGE_BASE);
}

/* GRAPHICS_RELEASE keeps its v12 effect on the Display Copper and, in its bus transaction, sets
 * STOP, clears ONCE and discards the commit (peripherals v14, Stopping). A frame in flight still
 * completes and is published. An open upload is aborted too. */
uint64_t gfx2_graphics_release(uint8_t *state, uint32_t value)
{
    if (value != 1) {
        return BUS_REFUSAL(VALUE);
    }
    video_extension_write(state, VIDEO_DISPLAY_COPPER_SELECT, 0);
    gfx2_word_write(state, GFX2_CONTROL, GFX2_CONTROL_STOP);
    if (graphics_is_compact(state)) {
        gfx2_job_abort(state);
        gfx2_word_write(state, GFX2_PALETTE_PENDING, 0);
        gfx2_word_write(state, GFX2_LIST_ERROR, 0);
    }
    gfx2_commit_release(state);
    gfx2_upload_abort(state);
    return CONS32_BUS_READY;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
