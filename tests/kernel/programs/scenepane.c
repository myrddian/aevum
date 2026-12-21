/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32_draw.h>
#include <kernel.h>
#include <cons32.h>
#include <string.h>

/* A normal pixel console is the interface between the producer and the
 * display task. Only the latter can touch the hardware working set. */
#define WIDTH 320
#define HEIGHT 240
#define BYTES (WIDTH * HEIGHT)
#define TRY(call) do { if (call) { return __LINE__; } } while (0)

static int paint(bool pane)
{
    uint8_t *pixels;
    int32_t w, h;

    TRY(ConSurface(0, &pixels, &w, &h));
    TRY(w != WIDTH || h != HEIGHT);
    TRY(GraphicsOwned() == 1);
    TRY((int32_t)GraphicsCommit() != KERR_REFUSED);
    TRY((int32_t)GraphicsUploadOpen(0, 4) != KERR_REFUSED);
    memset(pixels, 18, 100 * WIDTH);
    memset(pixels + 100 * WIDTH, 20, (HEIGHT - 100) * WIDTH);
    for (int32_t y = 16; y < 24; y++) {
        memset(pixels + y * WIDTH + 16, 19, 8);
    }
    TRY(ConDamage(0, 0, 0, WIDTH, HEIGHT));
    while (pane) {
        WaitFrame();
    }
    return 0;
}

static int produce(uint8_t **pixels, int32_t *console)
{
    int32_t damage[4];

    *console = ConCreatePixels(WIDTH, HEIGHT);
    TRY(*console < 0);
    TRY(ConSurface(*console, pixels, NULL, NULL));
    TRY(ConChildren(*console));
    int32_t child = TaskRunWith("/BIN/TST/SCENEPANE", "draw", TASK_INTERACTIVE, 0);
    TRY(ConChildren(0));
    TRY(child < 0);
    int32_t result = TaskWait(child);
    if (result) {
        return result;
    }
    TRY(ConDamageTake(*console, damage) != 1 || damage[0] || damage[1] ||
        damage[2] != WIDTH || damage[3] != HEIGHT);
    return 0;
}

static int present(CoreContext ctx, uint8_t *pixels)
{
    CoreResource image;
    CoreView screen, view;
    CoreSurface desc = {0, WIDTH, HEIGHT, WIDTH, 8, CORE_VRAM, 0, 0};
    CoreFrame frame;
    CoreFence fence;
    CoreRect all = {0, 0, 1024, 768};
    CoreRect background = {200, 100, 200, 160};
    CoreRect clip = {0, 0, 160, 120};
    uint32_t palette[] = {0x102030, 0x405060, 0x00ff00, 0xff0000, 0x0000ff};

    TRY(core_palette(ctx, 0, 16, palette, 5));
    TRY(core_alloc(ctx, CORE_VRAM, BYTES, 0, &image));
    TRY(core_view(ctx, image, &desc, &view));
    TRY(core_upload(ctx, image, 0, pixels, BYTES, NULL));
    TRY(core_backbuffer(ctx, CORE_RASTER_BACK, &screen));
    TRY(core_begin(ctx, &frame));
    TRY(draw_fill(&frame, screen, all, 16, 0));
    TRY(draw_fill(&frame, screen, background, 17, 0));
    TRY(draw_copy(&frame, screen, 200, 100, view, clip, 0));
    TRY(core_submit(&frame, &fence));
    TRY(core_wait(ctx, fence, CORE_PUBLISHED, 2000));
    return 0;
}

int main(int argc, char **argv)
{
    CoreContext ctx;
    uint8_t *pixels;
    int32_t console;

    TRY(DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PROBE, 0, 0, 0) != 1);
    if (argc > 1) {
        return paint(argv[1][0] == 'p');
    }
    TRY(core_open(CORE_1024, 0, &ctx));
    int result = produce(&pixels, &console);
    if (result) {
        return result;
    }
    result = present(ctx, pixels);
    if (result) {
        return result;
    }
    TRY(ConFree(console));
    cons32_print("SCENEPANE surface published\n");
    GetChar();
    return core_close(ctx);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
