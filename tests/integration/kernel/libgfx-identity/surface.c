/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "identity.h"

#include <string.h>

/* The producer has its own address space. Only the display owner can
 * publish its pixels, including after the producer has exited. */
#define WIDTH 160
#define HEIGHT 120

static int32_t produce(int32_t index)
{
    uint8_t *pixels;
    int32_t width, height;

    CHECK(GraphicsOwned() == 0);
    CHECK((int32_t)GraphicsCommit() == KERR_REFUSED);
    CHECK((int32_t)GraphicsUploadOpen(0, 4) == KERR_REFUSED);
    CHECK(ConSurface(0, &pixels, &width, &height) == 0);
    CHECK(width == WIDTH && height == HEIGHT);
    memset(pixels, index, WIDTH * HEIGHT);
    CHECK(ConDamage(0, 0, 0, WIDTH, HEIGHT) == 0);
    while (index == 4) {
        WaitFrame();
    }
    return 0;
}

static int32_t session(void)
{
    uint8_t *pixels;
    int32_t dirty[4];
    int32_t console = ConCreatePixels(WIDTH, HEIGHT);

    CHECK(console > 0);
    CHECK(ConSurface(console, &pixels, NULL, NULL) == 0);
    OK(gfx_open(CONS32_GFX_BUFFERED_640, 0));
    OK(identity_palette());
    for (int32_t n = 1; n <= 4; n++) {
        char mode[2] = {'0' + n, 0};
        CHECK(ConChildren(console) == 0);
        int32_t id = TaskRunWith("/BIN/TST/GFXID", mode, TASK_INTERACTIVE, 0);
        CHECK(ConChildren(0) == 0 && id > 0);
        if (n == 4) {
            uint32_t start = *CONS32_VIDEO_FRAME;
            while (ConDamageTake(console, dirty) != 1) {
                CHECK(*CONS32_VIDEO_FRAME - start < 120u);
                WaitFrame();
            }
            CHECK(TaskKill(id) == 0);
        } else {
            CHECK(TaskWait(id) == 0);
            CHECK(ConDamageTake(console, dirty) == 1);
        }
        CHECK(!dirty[0] && !dirty[1] && dirty[2] == WIDTH && dirty[3] == HEIGHT);
        CHECK(pixels[0] == n && pixels[WIDTH * HEIGHT - 1] == n);
        CHECK(GraphicsOwned() == 1 && SceneLessee() == 0);
        OK(gfx_fill(0, 0, 640, 480, 7));
        if (n != 4) {
            OK(gfx_raster_copy(16, 16, pixels, WIDTH, WIDTH, HEIGHT));
        }
        OK(gfx_fill(200, 60, 20, 32, 5));
        OK(identity_show(n));
    }
    CHECK(ConFree(console) == 0);
    OK(gfx_close());
    return 0;
}

int32_t main(int32_t argc, char **argv)
{
    static int32_t (*const tests[1])(void) = {session};

    CHECK(DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PROBE, 0, 0, 0) == 1);
    if (argc > 1) {
        return produce(argv[1][0] - '0');
    }
    return identity_run("surface", tests, 1);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
