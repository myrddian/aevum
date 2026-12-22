/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "session.h"

/* Sessions of the V2 driver on a Graphics V2 machine with the oracle sizes (Graphics V2 Stage 7,
 * Task 4). The probe is the first program of its machine, so the device counters start at zero.
 * It is linked with build/libgfx-core.o for the gfx2_* names session_batch.c calls. */

#define DISPLAY_WORDS 7u

/* The seven registers a session saves at open and restores at close. */
static void display_read(uint32_t *words)
{
    words[0] = *AEVUM_MODE;
    words[1] = *AEVUM_VIDEO_RASTER;
    words[2] = *AEVUM_PRESENT_CONTROL;
    words[3] = *AEVUM_PRESENT_ORIGIN;
    words[4] = *AEVUM_PRESENT_CLIP_ORIGIN;
    words[5] = *AEVUM_PRESENT_CLIP_SIZE;
    words[6] = *AEVUM_PRESENT_KEY;
}

static int32_t display_is(const uint32_t *expected)
{
    uint32_t now[DISPLAY_WORDS];

    display_read(now);
    for (uint32_t i = 0; i < DISPLAY_WORDS; i++) {
        CHECK(now[i] == expected[i]);
    }
    CHECK((*GFX_CONTROL & 1u) != 0 && (*GFX_STATUS & 3u) == 0);
    return 0;
}

static int32_t caps_v2(void)
{
    uint32_t words[9] = {9, 9, 9, 9, 9, 9, 9, 9, 9};
    AevumGfxCaps *caps = (AevumGfxCaps *)words;

    OK(gfx_caps(caps));
    CHECK(caps->driver == AEVUM_GFX_DRIVER_V2 && caps->tram_input == 524288u);
    CHECK(caps->tram_map == 65536u && caps->tram_output == 32768u && caps->vram == 16777216u);
    CHECK(caps->asset_free == 8388608u && caps->reserved[0] == 0 && caps->reserved[1] == 0);
    CHECK(words[8] == 9);
    return 0;
}

/* open_close_v2: the open publishes one empty frame that names the mode's raster pair, and the
 * close leaves the device stopped and idle with the display as the session found it. */
static int32_t open_close_v2(void)
{
    uint32_t found[DISPLAY_WORDS], before[DISPLAY_WORDS];
    AevumGfxCaps closed;

    display_read(found);
    *AEVUM_PRESENT_ORIGIN = 0x00030005u;
    *AEVUM_PRESENT_CLIP_ORIGIN = 0x00020001u;
    *AEVUM_PRESENT_CLIP_SIZE = 0x00C80140u;
    *AEVUM_PRESENT_KEY = 7u;
    display_read(before);
    CHECK(*FRAME_PUBLISHED == 0 && *COMMIT_SEQ == 0);

    OK(gfx_open(AEVUM_GFX_BUFFERED_1024, 0));
    CHECK(caps_v2() == 0);
    CHECK(*FRAME_PUBLISHED == 1u && *FRAME_STARTED == 1u && *COMMIT_SEQ == 1u);
    CHECK(*AEVUM_VIDEO_RASTER == 1u && *AEVUM_MODE == 0 && *AEVUM_PRESENT_CONTROL == 0);
    CHECK(SLOT(0)[0] == 0 && SLOT(0)[1] == 0x000C0000u && SLOT(0)[2] == 0x00180000u);
    CHECK(SLOT(0)[3] == 0x001CB000u && SLOT(0)[5] == 3u);
    CHECK(SLOT(1)[0] == 0 && SLOT(1)[1] == 0x03000400u && SLOT(1)[2] == 1024u);
    CHECK(SLOT(1)[3] == 0x80001003u && SLOT(2)[1] == 0x03000400u && SLOT(2)[3] == 0x80003003u);
    CHECK(LIST[0] == FENCE && LIST[1] == JUMP_512);
    OK(gfx_close());
    CHECK(display_is(before) == 0);
    CHECK(gfx_caps(&closed) == AEVUM_DEVICE_INVALID && *FRAME_PUBLISHED == 1u);

    OK(gfx_open(AEVUM_GFX_DIRECT_640, AEVUM_GFX_TEXT_OVERLAY));
    CHECK(*AEVUM_VIDEO_RASTER == 0 && *AEVUM_MODE == 2u && *FRAME_PUBLISHED == 2u);
    CHECK(SLOT(0)[0] == 0x00220000u && SLOT(0)[1] == 0x002E0000u && SLOT(0)[5] == 3u);
    CHECK(SLOT(1)[1] == 0x01E00280u && SLOT(1)[2] == 640u && SLOT(2)[2] == 640u);
    OK(gfx_close());
    CHECK(display_is(before) == 0);

    *AEVUM_PRESENT_ORIGIN = found[3];
    *AEVUM_PRESENT_CLIP_ORIGIN = found[4];
    *AEVUM_PRESENT_CLIP_SIZE = found[5];
    *AEVUM_PRESENT_KEY = found[6];
    return 0;
}

/* Steps an admitted operation to its end, a frame at a time. */
static int32_t finish(uint32_t *result)
{
    for (uint32_t i = 0; i < 600u; i++) {
        int32_t status = gfx_step(NULL, 0, result);
        if (status != AEVUM_DEVICE_PENDING) {
            return status;
        }
        WaitFrame();
    }
    return AEVUM_DEVICE_PENDING;
}

/* The synchronous drawing calls with interrupts off while the earlier flush has not started:
 * each is busy, records nothing and leaves no operation behind (ruling G13). */
static int32_t busy_calls(void)
{
    static const uint8_t bytes[16] = {1, 2, 3};
    AevumGfxBlit copy = {0, 0, 0, 0, 30, 30, 8, 8, 0};
    AevumGfxBand band = {40 * 256, 90 * 256, 0, 0, 100, 3, 7};

    CHECK(gfx_rect(20, 20, 9, 9, 7) == AEVUM_DEVICE_BUSY);
    CHECK(gfx_line(0, 0, 9, 9, 7) == AEVUM_DEVICE_BUSY);
    CHECK(gfx_blit(&copy) == AEVUM_DEVICE_BUSY);
    CHECK(gfx_blit_key(&copy) == AEVUM_DEVICE_BUSY);
    CHECK(gfx_buffered_bands(&band, 1) == AEVUM_DEVICE_BUSY);
    CHECK(gfx_raster_copy(0, 0, bytes, 4, 4, 4) == AEVUM_DEVICE_BUSY);
    CHECK(gfx_text(0, 0, bytes, 3, 7, 8) == AEVUM_DEVICE_BUSY);
    return 0;
}

/* The _begin forms never sleep: a call is recorded at once, or is an operation that gfx_step
 * finishes. With interrupts off a call that would have to wait returns BUSY and changes nothing. */
static int32_t step_forms(void)
{
    uint32_t fence = 0, first = 0;

    OK(gfx_open(AEVUM_GFX_BUFFERED_640, 0));
    OK(gfx_fill_begin(0, 0, 640, 480, 1));
    OK(gfx_rect_begin(5, 5, 20, 20, 2));
    CHECK(gfx_present_begin() == AEVUM_DEVICE_PENDING);
    CHECK(gfx_fill(0, 0, 4, 4, 3) == AEVUM_DEVICE_BUSY);
    CHECK(finish(&fence) == AEVUM_DEVICE_OK && fence == 1u);

    /* Force a real queue behind a long no-flip frame. */
    OK(gfx_fill(0, 0, 640, 480, 4));
    OK(gfx_flush(0, &first));
    OK(gfx_fill(0, 0, 8, 8, 4));
    OK(gfx_flush(0, &first));
    uint32_t seq = *COMMIT_SEQ;
    __builtin_di();
    int32_t fill = gfx_fill(8, 0, 8, 8, 5);
    int32_t flush = gfx_flush(AEVUM_GFX_FLIP, &fence);
    int32_t others = busy_calls();
    __builtin_ei();
    CHECK(fill == AEVUM_DEVICE_BUSY && flush == AEVUM_DEVICE_BUSY && *COMMIT_SEQ == seq);
    if (others != 0) {
        return others;
    }
    CHECK(gfx_fill_begin(16, 0, 8, 8, 6) == AEVUM_DEVICE_PENDING);
    CHECK(gfx_fill(0, 0, 1, 1, 1) == AEVUM_DEVICE_BUSY);
    CHECK(finish(NULL) == AEVUM_DEVICE_OK && gfx2_started(first));
    __builtin_di();
    fill = gfx_fill(8, 0, 8, 8, 5);
    __builtin_ei();
    CHECK(fill == AEVUM_DEVICE_OK && *COMMIT_SEQ == seq);
    /* The new batch holds the fill that waited and this one, and nothing of the busy calls. */
    CHECK(LIST[1] == 0x350000C0u && SLOT(192)[3] == 16u && SLOT(192)[7] == 6u);
    CHECK(LIST[2] == 0x350000C1u && SLOT(193)[3] == 8u && SLOT(193)[7] == 5u);

    /* A flush with the flip is a publication too: the session's second, and the present its
     * third. The damage lists follow the page each one frees. */
    AevumGfxRect areas[AEVUM_GFX_DAMAGE_LIMIT];
    uint32_t count = 0, generation = 0, later = 0;
    OK(gfx_damage_read(areas, AEVUM_GFX_DAMAGE_LIMIT, &count, &generation));
    OK(gfx_flush(AEVUM_GFX_FLIP, &first));
    OK(gfx_damage_read(areas, AEVUM_GFX_DAMAGE_LIMIT, &count, &later));
    CHECK(later != generation && first == *COMMIT_SEQ);
    OK(gfx_present(&fence));
    CHECK(fence == 3u && *COMMIT_SEQ == seq + 2u);

    CHECK(gfx_present_begin() == AEVUM_DEVICE_PENDING);
    OK(gfx_close());
    CHECK((*GFX_CONTROL & 1u) != 0 && (*GFX_STATUS & 3u) == 0 && *COMMIT_SEQ == seq + 3u);
    return 0;
}

int32_t main(void)
{
    static int32_t (*const tests[])(void) = {open_close_v2, step_forms, session_calls,
                                             session_batch, session_text, session_line,
                                             session_queue};

    for (uint32_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
        int32_t result = tests[i]();
        if (result) {
            Print("LIBGFX V2 session test %u check %d\n", i, result);
            return 1;
        }
    }
    Print("LIBGFX V2 session checks passed\n");
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
