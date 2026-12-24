/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "long_frame.h"

/* Uploads and bitmaps of the V2 driver. It reads the device's own counters, and draws the three
 * bitmaps of its last test for the host to compare with their bytes (libgfx_upload.py):
 * `chunked` at 500000, `padded` at 501004 and `stepped` at 50101C of VRAM. */

#define UPLOAD_REFUSALS GFX_REGISTER(0x334u)
#define UPLOAD_DEST GFX_REGISTER(0x340u)
#define UPLOAD_LENGTH GFX_REGISTER(0x344u)
#define UPLOAD_CONTROL GFX_REGISTER(0x348u)
#define UPLOAD_STATUS GFX_REGISTER(0x34Cu)
#define UPLOAD_VALIDATING 0x20u /* state IDLE, and the last OPEN refused with result 2 */
#define HEAP 0x500000u
#define STAGING 0x400000u
#define CHUNKED_BYTES 4100u /* 100 x 41: four chunks of 1,024 bytes and one of 4 */

static uint8_t image[CHUNKED_BYTES];

/* The library's upload-lock counters (system/libgfx/v2_pages.c). */
static uint32_t page_stat(uint32_t which)
{
    uint32_t stats[GFX2_PAGE_STATS];

    gfx2_pages_probe(0, stats);
    return stats[which];
}

/* Locked OPENs: refused by the device, or held back by the library, which predicted 4. */
static uint32_t locks(void)
{
    return *UPLOAD_REFUSALS + page_stat(GFX2_PAGES_SKIPPED);
}

static void paint(uint32_t seed)
{
    for (uint32_t i = 0; i < sizeof(image); i++) {
        image[i] = (uint8_t)(seed + i * 7u + (i >> 8));
    }
}

/* upload_busy_and_locked. With interrupts off inside a commit's copy window the upload is busy
 * and its OPEN is refused, so nothing is written. An upload to a bitmap that the batch names
 * flushes the batch first. One made while the driver's own frame is in flight is refused by the
 * device until that frame is published, and then succeeds. */
static int32_t upload_busy_and_locked(void)
{
    uint32_t bitmap = 0, fence = 0;

    OK(gfx_open(AEVUM_GFX_BUFFERED_640, 0));
    OK(gfx_bitmap_alloc(16, 16, &bitmap));
    paint(1);
    OK(gfx_bitmap_upload(bitmap, image, 256, 16));
    CHECK(*UPLOAD_REFUSALS == 0 && *UPLOAD_DEST == HEAP && *UPLOAD_LENGTH == 256u);

    /* A commit queued behind a frame that is still drawing: the device refuses an upload until it
     * has checked that commit, and with interrupts off the upload cannot wait for it. */
    OK(long_frame(&fence));
    uint32_t seq = *COMMIT_SEQ;
    OK(gfx2_commit_start(GFX2_PART_OWNER, 0, &fence));
    __builtin_di();
    int32_t busy = gfx_bitmap_upload(bitmap, image + 4, 256, 16);
    uint32_t upload = *UPLOAD_STATUS;
    __builtin_ei();
    CHECK(*COMMIT_SEQ == seq + 1u);
    CHECK(busy == AEVUM_DEVICE_BUSY && *UPLOAD_REFUSALS == 1u && upload == UPLOAD_VALIDATING);
    OK(gfx_frame_wait(fence, AEVUM_GFX_FRAME_PUBLISHED, 0xffffffffu));

    AevumGfxBlit blit = {bitmap, AEVUM_GFX_RASTER, 0, 0, 8, 8, 16, 16, 0};
    OK(gfx_blit(&blit));
    seq = *COMMIT_SEQ;
    OK(gfx_bitmap_upload(bitmap, image + 2, 256, 16));
    CHECK(*COMMIT_SEQ == seq + 1u && locks() > 1u);
    CHECK(gfx_frame_wait(seq + 1u, AEVUM_GFX_FRAME_PUBLISHED, 0) == AEVUM_DEVICE_OK);

    OK(gfx_blit(&blit));
    OK(gfx_flush(AEVUM_GFX_FLIP, &fence));
    uint32_t refusals = locks();
    CHECK(gfx_frame_wait(fence, AEVUM_GFX_FRAME_PUBLISHED, 0) == AEVUM_DEVICE_PENDING);
    OK(gfx_bitmap_upload(bitmap, image + 3, 256, 16));
    CHECK(locks() > refusals);
    CHECK(gfx_frame_wait(fence, AEVUM_GFX_FRAME_PUBLISHED, 0) == AEVUM_DEVICE_OK);
    OK(gfx_close());
    return 0;
}

/* What a frame locks is only what its own batch named, because a batch withdraws the surfaces
 * of the one before it. An upload to a bitmap that an earlier, published batch named is refused
 * only until the next frame starts, and is done before that frame is published. And the rows of
 * a gfx_raster_copy recorded while the frame of the last one runs are staged beside its rows, on
 * other pages, so that upload is not refused at all. */
static int32_t locks_avoided(void)
{
    uint32_t bitmap = 0, fence = 0;

    OK(gfx_open(AEVUM_GFX_BUFFERED_640, 0));
    OK(gfx_bitmap_alloc(16, 16, &bitmap));
    AevumGfxBlit blit = {bitmap, AEVUM_GFX_RASTER, 0, 0, 8, 8, 16, 16, 0};
    OK(gfx_blit(&blit));
    OK(gfx_present(NULL));
    OK(gfx_fill(0, 0, 64, 64, 2));
    OK(gfx_flush(0, &fence));
    OK(gfx_bitmap_upload(bitmap, image, 256, 16));
    CHECK(gfx_frame_wait(fence, AEVUM_GFX_FRAME_PUBLISHED, 0) == AEVUM_DEVICE_PENDING);
    OK(gfx_present(NULL));
    uint32_t refusals = locks();

    OK(gfx_raster_copy(0, 0, image, 64, 64, 32));
    CHECK(*UPLOAD_DEST == STAGING + 1024u && *UPLOAD_LENGTH == 1024u);
    OK(gfx_flush(0, &fence));
    OK(gfx_raster_copy(64, 0, image + 64, 64, 64, 32));
    CHECK(*UPLOAD_DEST == STAGING + 0x10000u + 1024u && locks() == refusals);
    CHECK(gfx_frame_wait(fence, AEVUM_GFX_FRAME_PUBLISHED, 0) == AEVUM_DEVICE_PENDING);
    OK(gfx_present(NULL));
    OK(gfx_raster_copy(0, 64, image, 64, 64, 32));
    CHECK(*UPLOAD_DEST == STAGING + 1024u && locks() == refusals);
    OK(gfx_close());
    return 0;
}

/* bitmap_free_waits: a free of a bitmap that the open batch names flushes the batch and waits,
 * and the next bitmap in its slot has another generation. One that nothing names frees at once.
 * With interrupts off the free cannot wait for the frame and is busy, and the bitmap stays. */
static int32_t bitmap_free_waits(void)
{
    uint32_t first = 0, second = 0, idle = 0;

    OK(gfx_open(AEVUM_GFX_BUFFERED_640, 0));
    OK(gfx_bitmap_alloc(8, 8, &first));
    OK(gfx_bitmap_alloc(8, 8, &idle));
    AevumGfxBlit blit = {first, AEVUM_GFX_RASTER, 0, 0, 0, 0, 8, 8, 0};
    OK(gfx_blit(&blit));
    uint32_t seq = *COMMIT_SEQ;
    OK(gfx_bitmap_free(idle));
    CHECK(*COMMIT_SEQ == seq);
    __builtin_di();
    int32_t busy = gfx_bitmap_free(first);
    __builtin_ei();
    CHECK(busy == AEVUM_DEVICE_BUSY && *COMMIT_SEQ == seq + 1u);
    OK(gfx_blit(&blit));
    OK(gfx_bitmap_free(first));
    CHECK(*COMMIT_SEQ == seq + 2u && (*GFX_STATUS & 3u) == 0);
    CHECK(gfx_blit(&blit) == AEVUM_DEVICE_INVALID);
    CHECK(gfx_bitmap_free(first) == AEVUM_DEVICE_INVALID);
    OK(gfx_bitmap_alloc(8, 8, &second));
    CHECK((second & 31u) == (first & 31u) && second != first && (second >> 5) > (first >> 5));
    OK(gfx_close());
    return 0;
}

/* The stepped form takes the rows in slices of at most 32 bytes and sends a chunk when no
 * further slice fits: 992 bytes of this bitmap's 1,200, then 208. Rows 41 bytes apart in RAM are
 * packed 40 apart. */
static int32_t stepped_upload(uint32_t bitmap, const uint8_t *bytes)
{
    AevumGfxProgress next;
    int32_t status = gfx_bitmap_upload_begin(bitmap, 29u * 41u + 40u, 41);

    for (uint32_t steps = 0; status == AEVUM_DEVICE_PENDING; steps++) {
        CHECK(steps < 100u && gfx_progress(&next) == AEVUM_DEVICE_PENDING && next.length <= 32u);
        status = gfx_step(bytes + next.offset, next.length, NULL);
    }
    return status == AEVUM_DEVICE_OK ? 0 : __LINE__;
}

/* upload_chunks. 4,100 bytes go as five chunks: the last OPEN is of 4 bytes at 4,096. A bitmap
 * 5 wide has a stride of 8: its rows, 7 apart in RAM, are padded with zero bytes over what an
 * earlier bitmap left there. No OPEN is refused. */
static int32_t upload_chunks(void)
{
    static const uint8_t ones[24] = {0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE,
                                     0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xEE,
                                     0xEE, 0xEE, 0xEE, 0xEE};
    uint32_t chunked = 0, wide = 0, padded = 0, stepped = 0;
    uint32_t refusals = locks();

    OK(gfx_open(AEVUM_GFX_BUFFERED_640, 0));
    paint(3);
    OK(gfx_bitmap_alloc(100, 41, &chunked));
    OK(gfx_bitmap_upload(chunked, image, CHUNKED_BYTES, 100));
    CHECK(*UPLOAD_DEST == HEAP + 4096u && *UPLOAD_LENGTH == 4u);

    OK(gfx_bitmap_alloc(8, 3, &wide));
    OK(gfx_bitmap_upload(wide, ones, 24, 8));
    OK(gfx_bitmap_free(wide));
    OK(gfx_bitmap_alloc(5, 3, &padded));
    OK(gfx_bitmap_upload(padded, image + 1, 19, 7));
    CHECK(*UPLOAD_DEST == HEAP + CHUNKED_BYTES && *UPLOAD_LENGTH == 24u);

    OK(gfx_bitmap_alloc(40, 30, &stepped));
    CHECK(stepped_upload(stepped, image + 5) == 0);
    CHECK(*UPLOAD_DEST == HEAP + CHUNKED_BYTES + 24u + 992u && *UPLOAD_LENGTH == 208u);
    CHECK(locks() == refusals);

    /* A bitmap 8 wide in the padded one's place shows its padding. */
    OK(gfx_bitmap_free(padded));
    OK(gfx_bitmap_alloc(8, 3, &wide));
    AevumGfxBlit shown[3] = {{chunked, AEVUM_GFX_RASTER, 0, 0, 0, 0, 100, 41, 0},
                             {wide, AEVUM_GFX_RASTER, 0, 0, 104, 0, 8, 3, 0},
                             {stepped, AEVUM_GFX_RASTER, 0, 0, 112, 0, 40, 30, 0}};
    for (uint32_t i = 0; i < 3u; i++) {
        OK(gfx_blit(&shown[i]));
    }
    OK(gfx_present(NULL));
    Print("show bitmaps\n");
    probe_pause();
    OK(gfx_close());
    return 0;
}

/* device_lost (kernel v15, a prototype of ADR 0070 decision 3): the emulator's test strobe,
 * GFX_CONTROL bit 3, raises a device LOST mid-session. The kernel acknowledges it and raises the
 * epoch, and the driver's next call rebuilds the device from its history, as after a hold, so
 * the program goes on drawing with nothing to do itself. The emulator keeps its own page locks
 * through a LOST, which the emptied tracker no longer predicts, so the LOST comes on an idle
 * device here, and the probe still finds no missed lock. */
static int32_t device_lost(void)
{
    uint32_t bitmap = 0, fence = 0;
    uint32_t losts = page_stat(GFX2_PAGES_LOSTS);

    OK(gfx_open(AEVUM_GFX_BUFFERED_640, 0));
    OK(gfx_bitmap_alloc(16, 16, &bitmap));
    paint(9);
    OK(gfx_bitmap_upload(bitmap, image, 256, 16));
    AevumGfxBlit blit = {bitmap, AEVUM_GFX_RASTER, 0, 0, 8, 8, 16, 16, 0};
    OK(gfx_blit(&blit));
    OK(gfx_flush(AEVUM_GFX_FLIP, &fence));
    OK(gfx_frame_wait(fence, AEVUM_GFX_FRAME_PUBLISHED, 0xffffffffu));
    uint32_t epoch = GraphicsEpoch();
    *GFX_CONTROL = (*GFX_CONTROL & 3u) | 8u;
    OK(gfx_bitmap_upload(bitmap, image + 1, 256, 16));
    CHECK((*GFX_STATUS & 0x800u) == 0 && GraphicsEpoch() == epoch + 1u);
    CHECK(page_stat(GFX2_PAGES_LOSTS) == losts + 1u);
    OK(gfx_blit(&blit));
    OK(gfx_flush(AEVUM_GFX_FLIP, &fence));
    OK(gfx_frame_wait(fence, AEVUM_GFX_FRAME_PUBLISHED, 0xffffffffu));
    OK(gfx_close());
    return 0;
}

int32_t main(void)
{
    static int32_t (*const tests[])(void) = {upload_busy_and_locked, locks_avoided,
                                             bitmap_free_waits, device_lost,
                                             upload_chunks};
    uint32_t stats[GFX2_PAGE_STATS];
    int32_t result = 0;
    uint32_t test = 0;

    for (; result == 0 && test < sizeof(tests) / sizeof(tests[0]); test++) {
        result = tests[test]();
    }
    gfx2_pages_probe(0, stats);
    if (result == 0 && stats[GFX2_PAGES_MISSED] != 0) {
        result = __LINE__;
    }
    if (result != 0) {
        Print("LIBGFX V2 upload test %u check %d\n", test - 1u, result);
    } else {
        Print("LIBGFX V2 upload checks passed\n");
        Print("pages: %u opens %u held %u confirmed\n", stats[0], stats[1], stats[3]);
        Print("pages: %u missed %u false %u unknown\n", stats[2], stats[4], stats[5]);
    }
    return result != 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
