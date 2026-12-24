/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "long_frame.h"

/* The V2 driver's core on a Graphics V2 machine, below any session: the working set's layout,
 * the commit span, the gates and their record (spec/abi/libgfx-v3-frames.md). The tests share
 * one device, so each later one measures from the counters it finds. */

static int32_t set_layout(void)
{
    gfx2_set_init(GFX2_FRAME_RASTER_VALID);
    CHECK(LIST[0] == JUMP_512 && LIST[1] == JUMP_512);
    CHECK(LIST[512] == JUMP_1023 && LIST[513] == JUMP_1023 && LIST[1023] == 0);
    CHECK(SLOT(0)[0] == 0x00000000u && SLOT(0)[1] == 0x000C0000u);
    CHECK(SLOT(0)[2] == 0x00180000u && SLOT(0)[3] == 0x001CB000u);
    CHECK(SLOT(0)[4] == 0x01E00280u && SLOT(0)[5] == 1u);
    for (uint32_t i = 0; i < 16u; i++) {
        CHECK(SLOT(255)[i] == 0);
        CHECK(i < 6u || SLOT(0)[i] == 0);
    }
    CHECK(*COMMIT_SEQ == 0 && *GFX_CONTROL == 1u);
    return 0;
}

static int32_t commit_once(void)
{
    uint32_t stamp = 0;

    core_fill(0, 1, MODE_REPLACE);
    WaitFrame();
    OK(gfx2_commit_start(GFX2_PART_OWNER, 0, &stamp));
    CHECK(stamp == 1u && *COMMIT_SEQ == 1u && *GFX_CONTROL == 3u);
    CHECK(LIST[0] == FENCE && SLOT(255)[0] == 1u && SLOT(255)[1] == 1u);
    OK(core_settle());
    CHECK(*GFX_CONTROL == 3u && gfx2_started(stamp));
    OK(core_started(stamp));
    CHECK(*GFX_CONTROL == 3u && *FRAME_STARTED == 1u && *FRAME_COMMIT == 1u);
    core_frames(60);
    CHECK(*FRAME_STARTED == 1u && *FRAME_PUBLISHED == 1u && gfx2_published(stamp));
    return 0;
}

/* A part whose frame has started is armed again under the next commit's stamp. */
static int32_t rearm_after_start(void)
{
    uint32_t stamp = 0, seq = *COMMIT_SEQ;

    CHECK(LIST[0] == FENCE && SLOT(255)[0] == 1u && SLOT(255)[1] == seq);
    OK(gfx2_commit(GFX2_PART_OWNER, 0, &stamp));
    CHECK(LIST[0] == FENCE && SLOT(255)[0] == 1u && SLOT(255)[1] == seq + 1u);
    CHECK(LIST[512] == JUMP_1023 && SLOT(255)[2] == 0);
    CHECK(stamp == seq + 1u && *COMMIT_SEQ == stamp);
    return core_started(stamp);
}

/* An XOR drawn once is applied once: the frame does not start again in 60 blanks, and the page
 * it drew, shown by a second frame that only flips, holds FF. */
static int32_t xor_once(void)
{
    uint32_t stamp = 0, started = *FRAME_STARTED;

    core_fill(16, 0xFFu, MODE_XOR);
    OK(gfx2_commit(GFX2_PART_OWNER, 0, &stamp));
    OK(core_started(stamp));
    core_frames(60);
    CHECK(*FRAME_STARTED == started + 1u);

    core_empty();
    OK(gfx2_commit(GFX2_PART_OWNER, 1, &stamp));
    CHECK((SLOT(0)[5] & 0x10u) != 0);
    OK(gfx2_wait(stamp, AEVUM_GFX_FRAME_PUBLISHED, 0xffffffffu));
    CHECK(*FRAME_STARTED == started + 2u);
    probe_pause();
    return 0;
}

/* The device finds a bad command, here the STORE it does not have, once the frame has started. The frame is never published, and
 * the wait for it is INVALID. The next good frame publishes again. */
static int32_t bad_list_fails(void)
{
    uint32_t stamp = 0, published = *FRAME_PUBLISHED;

    LIST[1] = 0x310000C0u;
    OK(gfx2_commit(GFX2_PART_OWNER, 1, &stamp));
    CHECK(gfx2_wait(stamp, AEVUM_GFX_FRAME_PUBLISHED, 0xffffffffu) == AEVUM_DEVICE_INVALID);
    core_frames(2);
    CHECK(*FRAME_PUBLISHED == published && *FRAME_COMMIT == stamp && *COMMIT_REFUSALS == 1u);
    core_empty();
    OK(gfx2_commit(GFX2_PART_OWNER, 1, &stamp));
    OK(gfx2_wait(stamp, AEVUM_GFX_FRAME_PUBLISHED, 0xffffffffu));
    CHECK(*FRAME_PUBLISHED == published + 1u);
    return 0;
}

/* With interrupts off a commit behind one that is still queued is BUSY and changes nothing. With
 * the device idle it is made. */
static int32_t busy_without_sleep(void)
{
    uint32_t first = 0, queued = 0, second = 0;

    OK(long_frame(&first));
    core_empty();
    OK(gfx2_commit_start(GFX2_PART_OWNER, 0, &queued));
    uint32_t seq = *COMMIT_SEQ;
    __builtin_di();
    int32_t status = gfx2_commit(GFX2_PART_OWNER, 0, &second);
    uint32_t after = *COMMIT_SEQ;
    __builtin_ei();
    CHECK(status == AEVUM_DEVICE_BUSY && after == seq && second == 0);
    OK(gfx2_wait(queued, AEVUM_GFX_FRAME_PUBLISHED, 0xffffffffu));

    __builtin_di();
    status = gfx2_commit(GFX2_PART_OWNER, 0, &second);
    uint32_t control = *GFX_CONTROL;
    __builtin_ei();
    CHECK(status == AEVUM_DEVICE_OK && second == seq + 1u && control == 3u);
    return core_started(second);
}

int32_t main(void)
{
    static int32_t (*const tests[])(void) = {
        set_layout, commit_once,   rearm_after_start, xor_once,
        bad_list_fails, busy_without_sleep, core_frame_calls};

    int32_t result = core_begin();
    for (uint32_t i = 0; result == 0 && i < sizeof(tests) / sizeof(tests[0]); i++) {
        result = tests[i]();
        if (result) {
            Print("LIBGFX V2 core test %u check %d\n", i, result);
        }
    }
    if (result == 0) {
        Print("LIBGFX V2 core checks passed\n");
    }
    /* The task's end releases the graphics claim, which stops the device. */
    return result != 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
