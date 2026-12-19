/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "core.h"

/* Uploads and bitmaps of the V2 driver (Graphics V2 Stage 7, Task 5), as the boot session of a
 * Graphics V2 machine. It reads the device's own counters and leaves three bitmaps in the bitmap
 * heap, which keeps its contents after the session, for the host to read from VRAM in a
 * snapshot (libgfx-v2.sh): `chunked` at 500000, `padded` at 501004 and `stepped` at 50101C. */

#define UPLOAD_REFUSALS GFX_REGISTER(0x334u)
#define UPLOAD_DEST GFX_REGISTER(0x340u)
#define UPLOAD_LENGTH GFX_REGISTER(0x344u)
#define UPLOAD_CONTROL GFX_REGISTER(0x348u)
#define UPLOAD_STATUS GFX_REGISTER(0x34Cu)
#define UPLOAD_VALIDATING 0x20u /* state IDLE, and the last OPEN refused with result 2 */
#define HEAP 0x500000u
#define STAGING 0x400000u
#define CHUNKED_BYTES 4100u /* 100 x 41: four chunks of 1,024 bytes and one of 4 */
#define VRAM_PAGES 256u

static uint8_t image[CHUNKED_BYTES];

/* The library's upload-lock counters (system/libgfx/v2_pages.c), and shadow mode. */
static uint32_t page_stat(uint32_t which, uint32_t shadow)
{
    uint32_t stats[GFX2_PAGE_STATS];

    gfx2_pages_probe(shadow, stats);
    return stats[which];
}

/* Locked OPENs: refused by the device, or held back by the library, which predicted 4. */
static uint32_t locks(void)
{
    return *UPLOAD_REFUSALS + page_stat(GFX2_PAGES_SKIPPED, 0);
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

    OK(gfx_open(CONS32_GFX_BUFFERED_640, 0));
    OK(gfx_bitmap_alloc(16, 16, &bitmap));
    paint(1);
    OK(gfx_bitmap_upload(bitmap, image, 256, 16));
    CHECK(*UPLOAD_REFUSALS == 0 && *UPLOAD_DEST == HEAP && *UPLOAD_LENGTH == 256u);

    /* The commit span alone, so that its copy window is still open: gfx_flush would wait it
     * out. The empty batch makes it an empty frame. The check of `busy` holds only while the
     * upload reaches its OPEN within BANK_COPY_EDGES, 5,120 edges, of the COMMIT, which it does
     * because its rows go as they lie, with no packing. Measured at Stage 7 Task 6 with the
     * timer read around both calls: gfx2_commit_start takes 1,700 edges and gfx_bitmap_upload
     * 2,709 up to its return, so the OPEN comes at most 4,409 edges after the COMMIT and the
     * margin is at least 711 edges, and up to 2,411, since the COMMIT is written late in the
     * span. If either call grows past that, `busy` is CONS32_DEVICE_OK here and the check fails. */
    uint32_t seq = *COMMIT_SEQ;
    __builtin_di();
    int32_t committed = gfx2_commit_start(GFX2_PART_OWNER, 0, &fence);
    int32_t busy = gfx_bitmap_upload(bitmap, image + 4, 256, 16);
    uint32_t upload = *UPLOAD_STATUS;
    __builtin_ei();
    CHECK(committed == CONS32_DEVICE_OK && *COMMIT_SEQ == seq + 1u);
    CHECK(busy == CONS32_DEVICE_BUSY && *UPLOAD_REFUSALS == 1u && upload == UPLOAD_VALIDATING);
    OK(gfx_frame_wait(fence, CONS32_GFX_FRAME_PUBLISHED, 0xffffffffu));

    Cons32GfxBlit blit = {bitmap, CONS32_GFX_RASTER, 0, 0, 8, 8, 16, 16, 0};
    OK(gfx_blit(&blit));
    seq = *COMMIT_SEQ;
    OK(gfx_bitmap_upload(bitmap, image + 2, 256, 16));
    CHECK(*COMMIT_SEQ == seq + 1u && locks() > 1u);
    CHECK(gfx_frame_wait(seq + 1u, CONS32_GFX_FRAME_PUBLISHED, 0) == CONS32_DEVICE_OK);

    OK(gfx_blit(&blit));
    OK(gfx_flush(CONS32_GFX_FLIP, &fence));
    uint32_t refusals = locks();
    CHECK(gfx_frame_wait(fence, CONS32_GFX_FRAME_PUBLISHED, 0) == CONS32_DEVICE_PENDING);
    OK(gfx_bitmap_upload(bitmap, image + 3, 256, 16));
    CHECK(locks() > refusals);
    CHECK(gfx_frame_wait(fence, CONS32_GFX_FRAME_PUBLISHED, 0) == CONS32_DEVICE_OK);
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

    OK(gfx_open(CONS32_GFX_BUFFERED_640, 0));
    OK(gfx_bitmap_alloc(16, 16, &bitmap));
    Cons32GfxBlit blit = {bitmap, CONS32_GFX_RASTER, 0, 0, 8, 8, 16, 16, 0};
    OK(gfx_blit(&blit));
    OK(gfx_present(NULL));
    OK(gfx_fill(0, 0, 64, 64, 2));
    OK(gfx_flush(0, &fence));
    OK(gfx_bitmap_upload(bitmap, image, 256, 16));
    CHECK(gfx_frame_wait(fence, CONS32_GFX_FRAME_PUBLISHED, 0) == CONS32_DEVICE_PENDING);
    OK(gfx_present(NULL));
    uint32_t refusals = locks();

    OK(gfx_raster_copy(0, 0, image, 64, 64, 32));
    CHECK(*UPLOAD_DEST == STAGING + 1024u && *UPLOAD_LENGTH == 1024u);
    OK(gfx_flush(0, &fence));
    OK(gfx_raster_copy(64, 0, image + 64, 64, 64, 32));
    CHECK(*UPLOAD_DEST == STAGING + 0x10000u + 1024u && locks() == refusals);
    CHECK(gfx_frame_wait(fence, CONS32_GFX_FRAME_PUBLISHED, 0) == CONS32_DEVICE_PENDING);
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

    OK(gfx_open(CONS32_GFX_BUFFERED_640, 0));
    OK(gfx_bitmap_alloc(8, 8, &first));
    OK(gfx_bitmap_alloc(8, 8, &idle));
    Cons32GfxBlit blit = {first, CONS32_GFX_RASTER, 0, 0, 0, 0, 8, 8, 0};
    OK(gfx_blit(&blit));
    uint32_t seq = *COMMIT_SEQ;
    OK(gfx_bitmap_free(idle));
    CHECK(*COMMIT_SEQ == seq);
    __builtin_di();
    int32_t busy = gfx_bitmap_free(first);
    __builtin_ei();
    CHECK(busy == CONS32_DEVICE_BUSY && *COMMIT_SEQ == seq + 1u);
    OK(gfx_blit(&blit));
    OK(gfx_bitmap_free(first));
    CHECK(*COMMIT_SEQ == seq + 2u && (*GFX_STATUS & 3u) == 0);
    CHECK(gfx_blit(&blit) == CONS32_DEVICE_INVALID);
    CHECK(gfx_bitmap_free(first) == CONS32_DEVICE_INVALID);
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
    Cons32GfxProgress next;
    int32_t status = gfx_bitmap_upload_begin(bitmap, 29u * 41u + 40u, 41);

    for (uint32_t steps = 0; status == CONS32_DEVICE_PENDING; steps++) {
        CHECK(steps < 100u && gfx_progress(&next) == CONS32_DEVICE_PENDING && next.length <= 32u);
        status = gfx_step(bytes + next.offset, next.length, NULL);
    }
    return status == CONS32_DEVICE_OK ? 0 : __LINE__;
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

    OK(gfx_open(CONS32_GFX_BUFFERED_640, 0));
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
    OK(gfx_close());
    return 0;
}

/* With a window already open, a replacement of two staged entries is busy. Closing the
 * session must still place both old values. The host checks the map store in the snapshot. */
static int32_t staged_replacement(void)
{
    static const uint16_t old[2] = {0x1234, 0x5678};
    static const uint16_t newer[2] = {0x1111, 0x2222};

    OK(gfx_open(CONS32_GFX_BUFFERED_640, 0));
    OK(gfx_map_upload(0, 1, old, sizeof(old)));
    __builtin_di();
    *UPLOAD_DEST = STAGING;
    *UPLOAD_LENGTH = 4;
    *UPLOAD_CONTROL = 1;
    Cons32DeviceStatus status = gfx_map_upload(0, 1, newer, sizeof(newer));
    *UPLOAD_CONTROL = 2;
    __builtin_ei();
    CHECK(status == CONS32_DEVICE_BUSY);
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
    uint32_t losts = page_stat(GFX2_PAGES_LOSTS, 0);

    OK(gfx_open(CONS32_GFX_BUFFERED_640, 0));
    OK(gfx_bitmap_alloc(16, 16, &bitmap));
    paint(9);
    OK(gfx_bitmap_upload(bitmap, image, 256, 16));
    Cons32GfxBlit blit = {bitmap, CONS32_GFX_RASTER, 0, 0, 8, 8, 16, 16, 0};
    OK(gfx_blit(&blit));
    OK(gfx_flush(CONS32_GFX_FLIP, &fence));
    OK(gfx_frame_wait(fence, CONS32_GFX_FRAME_PUBLISHED, 0xffffffffu));
    uint32_t epoch = GraphicsEpoch();
    *GFX_CONTROL = (*GFX_CONTROL & 3u) | 8u;
    OK(gfx_bitmap_upload(bitmap, image + 1, 256, 16));
    CHECK((*GFX_STATUS & 0x800u) == 0 && GraphicsEpoch() == epoch + 1u);
    CHECK(page_stat(GFX2_PAGES_LOSTS, 0) == losts + 1u);
    OK(gfx_blit(&blit));
    OK(gfx_flush(CONS32_GFX_FLIP, &fence));
    OK(gfx_frame_wait(fence, CONS32_GFX_FRAME_PUBLISHED, 0xffffffffu));
    OK(gfx_close());
    return 0;
}

/* One 4-byte OPEN at the last word of every 64 KiB page of the 16 MiB, never waiting. In shadow
 * mode each one reaches the device, which judges the library's prediction. */
static void sweep(void)
{
    static const uint32_t zero = 0;

    for (uint32_t page = 0; page < VRAM_PAGES; page++) {
        (void)gfx2_upload_step((page << 16) | 0xFFFCu, (const uint8_t *)&zero, 4);
    }
}

/* pages_agree: the library's lock prediction against the device's result 4, swept over every
 * page with a frame in flight, a frame queued behind one in flight, and an idle device. Every
 * refusal with 4 was predicted, and no predicted lock was accepted. */
static int32_t pages_agree(void)
{
    uint32_t a = 0, b = 0, fence = 0, second = 0;

    OK(gfx_open(CONS32_GFX_BUFFERED_640, 0));
    OK(gfx_bitmap_alloc(64, 64, &a));
    OK(gfx_bitmap_alloc(300, 300, &b));
    (void)page_stat(GFX2_PAGES_CHECKS, 1);
    Cons32GfxBlit blit = {a, CONS32_GFX_RASTER, 0, 0, 8, 8, 64, 64, 0};
    OK(gfx_blit(&blit));
    OK(gfx_flush(CONS32_GFX_FLIP, &fence));
    sweep();
    OK(gfx_frame_wait(fence, CONS32_GFX_FRAME_PUBLISHED, 0xffffffffu));
    sweep();
    Cons32GfxBlit wide = {b, CONS32_GFX_RASTER, 0, 0, 100, 100, 300, 300, 0};
    OK(gfx_blit(&wide));
    OK(gfx_flush(CONS32_GFX_FLIP, &fence));
    OK(gfx_fill(0, 0, 32, 32, 3));
    OK(gfx_flush(0, &second));
    sweep();
    OK(gfx_frame_wait(second, CONS32_GFX_FRAME_PUBLISHED, 0xffffffffu));
    sweep();
    uint32_t confirmed = page_stat(GFX2_PAGES_CONFIRMED, 0);
    CHECK(confirmed > 0);
    CHECK(page_stat(GFX2_PAGES_MISSED, 0) == 0 && page_stat(GFX2_PAGES_FALSE_BLOCKS, 0) == 0);
    OK(gfx_close());
    return 0;
}

/* The boot session is started again when it ends, and a second run would overwrite the bitmaps,
 * so the probe parks once it has printed its result. */
int32_t main(void)
{
    static int32_t (*const tests[])(void) = {upload_busy_and_locked, pages_agree, locks_avoided,
                                             bitmap_free_waits, staged_replacement, device_lost,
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
    for (;;) {
        WaitFrame();
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
