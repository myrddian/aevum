/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "identity.h"

#include <string.h>

#define SELF "/BIN/TST/GFXHOLD"
#define TRY(call) do { int32_t result_ = (call); if (result_) return result_; } while (0)

static uint8_t pixels[64];

static uint32_t event(void)
{
    for (;;) {
        int32_t e = GetEvent();
        if (e < 0 || (uint32_t)e >> 24 == CONS32_EVENT_GRAPHICS) {
            return (uint32_t)e & 255u;
        }
    }
}

/* Both programs use the same VRAM addresses. The lender destroys the borrower's data. */
static int32_t assets(bool erase, uint32_t *bitmap)
{
    uint16_t cell = erase ? 0 : 1;
    OK(gfx_bitmap_alloc(8, 8, bitmap));
    memset(pixels, erase ? 0 : 2, sizeof(pixels));
    OK(gfx_bitmap_upload(*bitmap, pixels, sizeof(pixels), 8));
    memset(pixels, 0, sizeof(pixels));
    if (!erase) {
        memset(pixels + 32, 0x11, 32);
    }
    OK(gfx_tile_upload(0, pixels, sizeof(pixels)));
    OK(gfx_map_upload(0, 1, &cell, 2));
    OK(gfx_scene_palette_set(1, erase ? 0 : 0x4488cc));
    OK(gfx_palette_set(2, erase ? 0 : 0xaa3300));
    OK(gfx_palette_set(3, erase ? 0 : 0x22bb00));
    OK(gfx_palette_set(4, erase ? 0 : 0x5533cc));
    return 0;
}

static int32_t scene(void)
{
    uint32_t fence;
    Cons32GfxBackground bg = {0};
    Cons32GfxComposition window = {1, 0, 0, {0, 0, 16, 8}, 1};
    bg.control = CONS32_BG_CTRL(1, 0, 0, 0, 0, 0, 0);
    OK(gfx_scene_size(16, 8, 0));
    OK(gfx_scene_background(0, &bg));
    OK(gfx_scene_compose(&window));
    OK(gfx_scene_submit(&fence));
    OK(gfx_scene_wait(fence));
    return 0;
}

static int32_t draw(uint32_t bitmap)
{
    Cons32GfxBlit copy = {bitmap, 0, 0, 0, 16, 0, 8, 8, 0};

    OK(gfx_fill(0, 0, 640, 480, 4));
    OK(gfx_present(NULL));
    OK(gfx_fill(0, 0, 640, 480, 1));
    OK(gfx_blit(&copy));
    memset(pixels, 3, sizeof(pixels));
    OK(gfx_raster_copy(24, 0, pixels, 8, 8, 8));
    OK(gfx_present(NULL));
    OK(gfx_scene_palette_set(3, 0x337799));
    OK(gfx_copper_begin(CONS32_GFX_COPPER_SCENE));
    OK(gfx_copper_move(0, CONS32_COPPER_BACKDROP, 3));
    OK(gfx_copper_commit(NULL));
    TRY(scene());
    OK(gfx_copper_off_begin(CONS32_GFX_COPPER_SCENE));
    /* The held front still uses the previous tile and backdrop. */
    memset(pixels, 0x22, 32);
    OK(gfx_tile_upload(1, pixels, 32));
    OK(gfx_scene_palette_set(2, 0x662288));
    OK(gfx_scene_size(16, 8, 2));
    memset(pixels, 3, sizeof(pixels));
    OK(gfx_bitmap_upload(bitmap, pixels, sizeof(pixels), 8));
    memset(pixels, 0, sizeof(pixels));
    OK(gfx_fill(32, 0, 8, 8, 2)); /* unflushed on the old back */
    return 0;
}

static int32_t borrower(bool exhaust)
{
    uint32_t bitmap, epoch, runs[64], count = 0;
    Cons32GfxFrame frame;

    OK(gfx_open(CONS32_GFX_BUFFERED_640, 0));
    epoch = GraphicsEpoch();
    if (exhaust) {
        while (count < 64 && (runs[count] = PagesTake(1)) != 0) {
            count++;
        }
        OK(gfx_fill(0, 0, 640, 480, 1));
        OK(gfx_present(NULL));
        while (count != 0) {
            PagesGive(runs[--count]);
        }
    } else {
        TRY(assets(false, &bitmap));
        TRY(draw(bitmap));
    }
    Print("GFXHOLD ready\n");
    while (GraphicsEpoch() == epoch) {
        WaitFrame();
    }
    if (exhaust) {
        IS(gfx_frame_status(&frame), CONS32_DEVICE_LOST);
        IS(gfx_fill(0, 0, 1, 1, 7), CONS32_DEVICE_LOST);
        OK(gfx_close());
        OK(gfx_open(CONS32_GFX_BUFFERED_640, 0));
        OK(gfx_close());
        Print("GFXHOLD lost and reopened\n");
    } else {
        __builtin_di();
        int32_t masked = gfx_wait_frame(NULL);
        __builtin_ei();
        CHECK(masked == CONS32_DEVICE_BUSY);
        IS(gfx_frame_status(&frame), CONS32_DEVICE_BUSY);
        IS(gfx_fill_begin(0, 0, 8, 8, 1), CONS32_DEVICE_BUSY);
        IS(gfx_present_begin(), CONS32_DEVICE_BUSY);
        IS(gfx_frame_wait(0, CONS32_GFX_FRAME_STARTED, 0), CONS32_DEVICE_CONFLICT);
        OK(gfx_wait_frame(NULL));
        OK(gfx_frame_status(&frame));
        Print("GFXHOLD restored\n");
        for (uint32_t i = 0; i < 420u; i++) {
            WaitFrame();
        }
        Cons32GfxBlit copy = {bitmap, 0, 0, 0, 40, 0, 8, 8, 0};
        OK(gfx_blit(&copy));
        OK(gfx_fill(0, 0, 16, 8, 1));
        OK(gfx_present(NULL));
        uint32_t fence = 0;
        OK(gfx_scene_submit(&fence));
        OK(gfx_scene_wait(fence));
        Print("GFXHOLD back\n");
    }
    for (;;) {
        WaitFrame();
    }
}

/* Leave room for only two 64 KiB runs. Forty complete replacements, each with a 4 KiB
 * upload, require reclamation. The last direct flip has a pending page sync at the hold. */
static int32_t direct(void)
{
    static uint8_t image[4096];
    uint32_t runs[64], count = 0;

    OK(gfx_open(CONS32_GFX_DIRECT_640, 0));
    uint32_t epoch = GraphicsEpoch();
    while (count < 64 && (runs[count] = PagesTake(1)) != 0) {
        count++;
    }
    CHECK(count >= 2);
    PagesGive(runs[--count]);
    PagesGive(runs[--count]);
    for (uint32_t i = 0; i < 40u; i++) {
        OK(gfx_fill(0, 0, 640, 480, 7));
        image[0] = (uint8_t)(i + 1u);
        OK(gfx_raster_copy(0, 0, image, 64, 64, 64));
        OK(gfx_present(NULL));
    }
    while (count != 0) {
        PagesGive(runs[--count]);
    }
    Print("GFXHOLD compacted\n");
    while (GraphicsEpoch() == epoch) {
        WaitFrame();
    }
    OK(gfx_pixel(1, 0, 12));
    OK(gfx_present(NULL));
    Print("GFXHOLD direct\n");
    for (;;) {
        WaitFrame();
    }
}

static int32_t lender(char mode)
{
    uint32_t bitmap;
    OK(GraphicsAcquire());
    OK(GraphicsLend(1));
    const char *arg = mode == 'x' ? "failure" : (mode == 'c' ? "repeat" : "draw");
    int32_t child = TaskRunWith(SELF, arg, TASK_INTERACTIVE, 0);
    CHECK(child > 0 && event() == 1);
    CHECK(event() == 2);
    OK(gfx_open(CONS32_GFX_BUFFERED_640, 0));
    TRY(assets(true, &bitmap));
    TRY(scene());
    OK(gfx_close());
    OK(GraphicsResume(child));
    Print("GFXHOLD resumed\n");
    for (;;) {
        WaitFrame();
    }
}

int32_t main(int32_t argc, char **argv)
{
    char mode = argc > 1 ? argv[1][0] : 'h';
    int32_t result = mode == 'd' || mode == 'f' ? borrower(mode == 'f') :
                     (mode == 'r' ? direct() : lender(mode));
    Print("GFXHOLD %c stopped at line %d\n", mode, result);
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
