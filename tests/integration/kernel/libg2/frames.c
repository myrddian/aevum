/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "probe.h"

#include <string.h>

/* LIBG2's frames, fences and waits (spec/abi/libg2-v1.md#frames-fences-and-waits), driven
 * through the owner part calls that build/libg2-core.o exports. With no argument the program
 * runs the tests that keep the session, then release_conflict, which ends it; "guard" runs
 * guard_refuses. */

#define OP_FILL 0x35u
#define RASTER 1u
#define FOREVER 0xffffffffu
#define LONG_FILLS 96u
#define SENTINEL 0x5EA15EA1u
#define COMMIT_PENDING 2u
#define COMMIT_STATE() ((*GFX_STATUS >> 4) & 3u)
#define OWNER_TRANSFER(n) (192u + (n))

static ProbeTransfer fill(uint32_t width, uint32_t height)
{
    ProbeTransfer t = {OP_FILL, 0, RASTER, 0, 0, width | height << 16, 7u, 0, 0};
    return t;
}

/* One part of `count` fills of the same size, committed with the raster flip. */
static AevumDeviceStatus part(uint32_t count, uint32_t width, uint32_t height, uint32_t *fence)
{
    ProbeTransfer t = fill(width, height);

    g2_part_open();
    for (uint32_t i = 0; i < count; i++) {
        g2_part_add(&t);
    }
    return g2_part_commit(1u, fence);
}

/* A frame that runs over several blanks: LONG_FILLS full-page fills. */
static AevumDeviceStatus long_part(uint32_t *fence)
{
    ProbeTransfer t = fill(1024u, 768u);

    g2_part_open();
    for (uint32_t i = 0; i < LONG_FILLS; i++) {
        g2_part_add(&t);
    }
    return g2_part_commit(1u, fence);
}

/* pending_span_closed: the PENDING span is finished when a commit returns. */
static bool span_closed(void)
{
    uint32_t control = *GFX_CONTROL & 3u;

    if (g2_probe_settling() || control < 2u) {
        return false;
    }
    return control == 2u || COMMIT_STATE() != COMMIT_PENDING;
}

/* one_frame: a frame runs once, between its start and its publication. */
static int32_t one_frame(void)
{
    uint32_t fence = 0;

    WaitFrame();
    OK(g2_slot_wait(true));
    uint32_t published = *FRAME_PUBLISHED;
    OK(part(1u, 64u, 64u, &fence));
    CHECK(fence == *COMMIT_SEQ && (*GFX_CONTROL & 3u) == 3u && span_closed());
    CHECK(*FRAME_PUBLISHED == published);
    OK(g2_frame_wait(fence, AEVUM_G2_STARTED, 0));
    CHECK((*GFX_CONTROL & 3u) == 3u);
    OK(g2_frame_wait(fence, AEVUM_G2_PUBLISHED, FOREVER));
    CHECK(*FRAME_PUBLISHED == published + 1u);
    uint32_t started = *FRAME_STARTED;
    for (uint32_t blank = 0; blank < 60u; blank++) {
        WaitFrame();
    }
    CHECK(*FRAME_STARTED == started && *FRAME_PUBLISHED == published + 1u);
    return 0;
}

/* pipeline_60hz and pending_span_closed: 30 parts back to back, each waiting only for its
 * predecessor's start, start on 30 blanks in a row and no commit replaces another. */
static int32_t pipeline_60hz(void)
{
    AevumG2Frame frame;
    uint32_t fence = 0;

    WaitFrame();
    uint32_t blank = *AEVUM_VIDEO_FRAME;
    uint32_t started = *FRAME_STARTED;
    uint32_t sequence = *COMMIT_SEQ;
    for (uint32_t i = 0; i < 30u; i++) {
        OK(g2_slot_wait(true));
        OK(part(1u, 100u, 100u, &fence));
        CHECK(span_closed());
    }
    OK(g2_frame_wait(fence, AEVUM_G2_STARTED, FOREVER));
    uint32_t blanks = *AEVUM_VIDEO_FRAME - blank;
    CHECK(*FRAME_STARTED == started + 30u && *COMMIT_SEQ == sequence + 30u);
    CHECK(*FRAME_COMMIT == fence && fence == sequence + 30u);
    if (blanks > 31u) {
        Print("pipeline_60hz: 30 starts took %u blanks\n", blanks);
        return __LINE__;
    }
    OK(g2_frame_status(&frame));
    CHECK(frame.transfers == 1u && frame.passes == 1u);
    OK(g2_frame_wait(fence, AEVUM_G2_PUBLISHED, FOREVER));
    return 0;
}

/* A short frame followed by a long one. Waiting for the short frame must
 * return while the long one is still rendering. */
static int32_t prior_publication(void)
{
    AevumG2Frame frame;
    uint32_t a, b;

    WaitFrame();
    OK(part(1u, 16u, 16u, &a));
    OK(g2_frame_wait(a, AEVUM_G2_STARTED, FOREVER));
    uint32_t started = *FRAME_STARTED;
    OK(long_part(&b));
    OK(g2_frame_wait(b, AEVUM_G2_STARTED, FOREVER));
    CHECK(*FRAME_COMMIT == b);
    OK(g2_frame_wait(a, AEVUM_G2_PUBLISHED, FOREVER));
    CHECK((int32_t)(*FRAME_PUBLISHED - started) >= 0);
    OK(g2_frame_status(&frame));
    CHECK(frame.published == a && frame.started == b);
    OK(g2_frame_wait(a, AEVUM_G2_PUBLISHED, 0));
    OK(g2_frame_wait(a, AEVUM_G2_PUBLISHED, FOREVER));
    CHECK(g2_frame_wait(b, AEVUM_G2_PUBLISHED, 0) == AEVUM_DEVICE_PENDING);
    OK(g2_frame_wait(b, AEVUM_G2_PUBLISHED, FOREVER));
    return 0;
}

/* status_words: the frame in flight as g2_frame_status reports it. The device has no cost
 * counters, so cost, remaining and deferred read zero (mmio-v14, frame timing profiles). */
static int32_t status_words(void)
{
    AevumG2Frame before, after;
    uint32_t fence = 0;

    g2_shadow_invalidate(); /* every word of the part is written, as bank_words counts below */
    OK(long_part(&fence));
    OK(g2_frame_wait(fence, AEVUM_G2_STARTED, FOREVER));
    OK(g2_frame_status(&before));
    WaitFrame();
    OK(g2_frame_status(&after));
    CHECK(before.state == 1u && after.state == 1u);
    CHECK(before.cost == 0 && before.remaining == 0 && *FRAME_COST == 0);
    CHECK(before.issued == fence && before.started == fence && before.deferred == 0);
    CHECK(after.passes == 1u && after.transfers == LONG_FILLS && after.submit_cost != 0);
    CHECK(after.bank_words == LONG_FILLS * 17u + 1u && after.text_bytes == 0 && after.refusal == 0);
    CHECK(g2_frame_status(NULL) == AEVUM_DEVICE_INVALID);
    OK(g2_frame_wait(fence, AEVUM_G2_PUBLISHED, FOREVER));
    OK(g2_frame_status(&after));
    CHECK(after.state == 0 && after.published == fence);
    return 0;
}

/* wait_results: a fence the session did not issue and a timeout. */
static int32_t wait_results(void)
{
    uint32_t fence = 0;

    OK(long_part(&fence));
    CHECK(g2_frame_wait(fence + 1u, AEVUM_G2_STARTED, 0) == AEVUM_DEVICE_INVALID);
    CHECK(g2_frame_wait(fence, 3u, 0) == AEVUM_DEVICE_INVALID);
    CHECK(g2_frame_wait(fence, AEVUM_G2_PUBLISHED, 1u) == AEVUM_DEVICE_PENDING);
    OK(g2_frame_wait(fence, AEVUM_G2_PUBLISHED, FOREVER));
    return 0;
}

/* wait_busy: with interrupts off a wait for a frame that is still drawing returns BUSY and
 * commits nothing. A user program cannot turn interrupts off, so its wait sleeps and is OK. */
static int32_t wait_busy(void)
{
    uint32_t running = 0;
    bool user = DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PROBE, 0, 0, 0) == 1;

    OK(long_part(&running));
    OK(g2_slot_wait(true));
    __builtin_di();
    AevumDeviceStatus wait = g2_frame_wait(running, AEVUM_G2_PUBLISHED, FOREVER);
    __builtin_ei();
    CHECK(wait == (user ? AEVUM_DEVICE_OK : AEVUM_DEVICE_BUSY) && *COMMIT_SEQ == running);
    OK(g2_frame_wait(running, AEVUM_G2_PUBLISHED, FOREVER));
    return 0;
}

/* part_limits: one part holds 223 transfers, the last in slot 191. */
static int32_t part_limits(void)
{
    ProbeTransfer t = fill(1u, 1u);
    uint32_t fence = 0;
    g2_part_open();
    CHECK(g2_part_fits(223u, 13u, 0) && !g2_part_fits(224u, 0, 0) && !g2_part_fits(0, 14u, 0));
    for (uint32_t i = 0; i < 223u; i++) {
        g2_part_add(&t);
    }
    CHECK(!g2_part_fits(1u, 0, 0) && g2_part_fits(0, 13u, 0));
    OK(g2_part_commit(1u, &fence));
    CHECK(LIST[223] == (OP_FILL << 24 | 191u) && LIST[224] == JUMP_512);
    CHECK(LIST[63] == (OP_FILL << 24 | 254u) && LIST[64] == (OP_FILL << 24 | 32u));
    OK(g2_frame_wait(fence, AEVUM_G2_PUBLISHED, FOREVER));
    return 0;
}

/* release_drawing: a GRAPHICS_RELEASE does not cancel the frame that is drawing. It publishes, its
 * wait is OK and the session still closes. */
static int32_t release_drawing(void)
{
    uint32_t running = 0;

    OK(long_part(&running));
    uint32_t published = *FRAME_PUBLISHED;
    *GRAPHICS_RELEASE = 1;
    OK(g2_frame_wait(running, AEVUM_G2_PUBLISHED, FOREVER));
    CHECK(*FRAME_PUBLISHED == published + 1u);
    CHECK(*FRAME_COMMIT == running && *COMMIT_SEQ == running);
    OK(g2_close());
    return 0;
}

static int32_t frames(void)
{
    OK(g2_open(AEVUM_G2_1024, 0));
    CHECK(one_frame() == 0);
    CHECK(pipeline_60hz() == 0);
    int32_t line = prior_publication();
    if (line) {
        return line;
    }
    CHECK(status_words() == 0);
    CHECK(wait_results() == 0);
    CHECK(wait_busy() == 0);
    CHECK(part_limits() == 0);
    return release_drawing();
}

/* guard_refuses, one trial: with every span from `from` on failing, a part of two fills writes
 * nothing after the failed span. Spans 1 and 2 write the slots, 3 the list words with JUMP 512,
 * 4 is the commit's start and 5 its PENDING span. */
static int32_t refused_from(uint32_t from)
{
    uint32_t fence = 0;

    SLOT(OWNER_TRANSFER(0))[6] = SENTINEL;
    SLOT(OWNER_TRANSFER(1))[6] = SENTINEL;
    LIST[1] = SENTINEL;
    g2_shadow_invalidate(); /* the probe wrote the bank behind the library */
    uint32_t sequence = *COMMIT_SEQ;
    uint32_t control = *GFX_CONTROL;
    g2_probe_fail_from(from);
    AevumDeviceStatus status = part(2u, 16u, 16u, &fence);
    g2_probe_fail_from(0);
    CHECK(status == AEVUM_DEVICE_CONFLICT && !g2_probe_settling());
    CHECK((SLOT(OWNER_TRANSFER(0))[6] == SENTINEL) == (from <= 1u));
    CHECK((SLOT(OWNER_TRANSFER(1))[6] == SENTINEL) == (from <= 2u));
    CHECK((LIST[1] == SENTINEL) == (from <= 3u));
    if (from <= 4u) {
        CHECK(*COMMIT_SEQ == sequence && *GFX_CONTROL == control);
    } else {
        CHECK(*COMMIT_SEQ == sequence + 1u && (*GFX_CONTROL & 3u) == 3u);
    }
    return 0;
}

static int32_t guard_refuses(void)
{
    uint32_t fence = 0;

    OK(g2_open(AEVUM_G2_1024, 0));
    g2_probe_fail_from(0);
    OK(part(2u, 16u, 16u, &fence));
    CHECK(g2_probe_spans() >= 5u);
    OK(g2_frame_wait(fence, AEVUM_G2_PUBLISHED, FOREVER));
    for (uint32_t from = 1; from <= 5u; from++) {
        CHECK(refused_from(from) == 0);
    }
    /* The kernel's release at a handover discards the commit whose PENDING span failed. */
    *GRAPHICS_RELEASE = 1;
    OK(g2_close());
    return 0;
}

int32_t main(int argc, char **argv)
{
    const char *name = argc > 1 ? argv[1] : "";
    int32_t result;

    result = strcmp(name, "guard") == 0 ? guard_refuses() : frames();
    if (result) {
        Print("LIBG2 frame check %d\n", result);
        return 1;
    }
    Print("LIBG2 frame checks passed\n");
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
