// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gravitas.h"
#include <cons32_draw.h>

static CoreView back, sheet;
static CoreFrame frame;
static uint32_t moves[720];

Cons32DeviceStatus sky_init(void)
{
    CoreResource asset;
    CoreSurface surface = {0, 640, HEIGHT, 640, 8, CORE_VRAM, 0, 0};
    TRY(core_backbuffer(ctx, CORE_RASTER_BACK, &back));
    TRY(core_alloc(ctx, CORE_VRAM, sizeof(art.pixels), 0, &asset));
    TRY(core_upload(ctx, asset, 0, art.pixels, sizeof(art.pixels), NULL));
    TRY(core_view(ctx, asset, &surface, &sheet));
    TRY(core_palette(ctx, 0, 0, art.palette, 256));
    for (uint32_t y = 0; y < 360; y++) {
        moves[2 * y] = CONS32_COPPER_MOVE(60 + y, CONS32_COPPER_RASTER_RGB(1));
        moves[2 * y + 1] = art.gradient[y];
    }
    TRY(lights_init());
    return core_copper_commit(ctx, moves, 360);
}

static Cons32DeviceStatus copy(int x, int y, int sx, int sy, int w, int h)
{
    CoreRect r = {sx, sy, w, h};
    return draw_copy(&frame, back, x, y, sheet, r, 0);
}

static Cons32DeviceStatus stars(void)
{
    for (uint32_t i = 0; i < well_count; i++) {
        int tile = sim.scene == SINGULARITY ? 1 : i == 1 ? 2 : 0;
        CoreRect r = {tile * 96, 704, 96, 96};
        int x = (wells[i].x >> 8) - 48, y = (wells[i].y >> 8) - 48;
        TRY(draw_key(&frame, back, x, y, sheet, r, 0, tile == 1 ? 0 : 3));
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus number(int col, uint32_t n)
{
    int x = 12 + col * 90;
    int offset = col == 5 ? 100 : 0;
    int digits[9];
    int count = 0;
    do {
        digits[count++] = n % 10;
        n /= 10;
    } while ((n || (col == 0 && count < 2)) && count < 9);
    while (count) {
        if (col == 0 && count == 1) {
            TRY(copy(x, 90, 80, 680, 8, 16));
            x += 8;
        }
        TRY(copy(x, 90, offset + digits[--count] * 8, 680, 8, 16));
        x += 8;
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus telemetry(void)
{
    uint32_t edges = sim.frame;
    TRY(copy(0, 60, 0, 608, 640, 56));
    TRY(number(0, !edges ? 0 : (160000000u + edges / 2) / edges));
    TRY(number(1, sim.paused || !edges ? 0 : 262144000u / edges));
    TRY(number(2, sim.build / 16));
    TRY(number(3, sim.send / 16));
    TRY(number(4, sim.wait / 16));
    TRY(number(5, edges / 16));
    return number(6, sim.tick);
}

Cons32DeviceStatus present(void)
{
    CoreFence fence;
    uint32_t bank;
    uint32_t start = TimeEdges();
    TRY(prepare());
    TRY(core_begin(ctx, &frame));
    TRY(record_step(&frame, &bank));
    TRY(copy(0, 0, 0, 0, 640, 480));
    TRY(lights(&frame, bank, back));
    TRY(stars());
    int row = 480 + sim.scene * 24;
    TRY(copy(5 + sim.scene * 125, 426, 0, row, 116, 24));
    TRY(copy(426, 17, 220, row, 206, 24));
    if (sim.scalar) {
        TRY(copy(276, 31, 440, 532, 128, 16));
    }
    if (sim.paused) {
        TRY(copy(548, 456, 440, 484, 60, 16));
    }
    if (sim.mute) {
        TRY(copy(491, 456, 440, 508, 40, 16));
    }
    if (sim.scene == SINGULARITY) {
        TRY(copy(240, 395, 440, 556, 164, 16));
    }
    if (sim.stats) {
        TRY(telemetry());
    }
    sim.build = TimeEdges() - start;
    start = TimeEdges();
    TRY(core_submit(&frame, &fence));
    sim.send = TimeEdges() - start;
    start = TimeEdges();
    TRY(core_wait(ctx, fence, CORE_PUBLISHED, 3000));
    sim.wait = TimeEdges() - start;
    return CONS32_DEVICE_OK;
}
