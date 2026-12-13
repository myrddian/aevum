/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <cons32_gfx2.h>
#include <cons32_gfxcore.h>
#include <cons32_pp.h>
#include <kernel.h>
#include <stdbool.h>
#include <string.h>

#define PERIOD 512u
#define SIDE 224u
#define CITY (640u * 480u)
#define WAVES (CITY + 3u * SIDE * SIDE)
#define BYTES (WAVES + 32u * 480u * 4u)

#define TRY(call)                                                                                  \
    do {                                                                                           \
        Cons32DeviceStatus result = (call);                                                        \
        if (result != CONS32_DEVICE_OK) {                                                          \
            return result;                                                                         \
        }                                                                                          \
    } while (0)

static struct {
    uint32_t palette[256], moves[1920];
    int32_t sine[512];
    uint8_t pixels[BYTES];
} art;

static CoreContext ctx;
static CoreView back, city, fields[3], water[32];
static CoreBinding background, glass;

/* Keep the backing VRAM allocation live for the lifetime of the managed views. */
static Cons32DeviceStatus textures(void)
{
    CoreResource input;
    uint32_t done;
    TRY(core_alloc(ctx, CORE_VRAM, BYTES, 0, &input));
    TRY(core_upload(ctx, input, 0, art.pixels, BYTES, &done));
    if (done != BYTES) {
        return CONS32_DEVICE_IO;
    }
    CoreSurface picture = {0, 640, 480, 640, 8, CORE_INPUT, CORE_MANAGED | CORE_WRAP, 0};
    TRY(core_view(ctx, input, &picture, &city));
    CoreSurface field = {CITY, SIDE, SIDE, SIDE, 8, CORE_INPUT, CORE_MANAGED | CORE_WRAP, 0};
    for (uint32_t i = 0; i < 3; i++) {
        TRY(core_view(ctx, input, &field, &fields[i]));
        field.offset += SIDE * SIDE;
    }
    CoreSurface rows = {WAVES, 4, 480, 4, 8, CORE_INPUT, CORE_MANAGED, 0};
    for (uint32_t i = 0; i < 32; i++) {
        TRY(core_view(ctx, input, &rows, &water[i]));
        rows.offset += 4 * 480;
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus bind(PPProgram *p, CoreBinding *effect)
{
    CoreProgram code;
    TRY(pp_end(p));
    TRY(core_program(ctx, CORE_PP_V1, p->words, p->pairs, &code));
    TRY(core_bind(ctx, code, effect));
    return core_bind_surface(ctx, *effect, 0, city);
}

static Cons32DeviceStatus programs(void)
{
    PPProgram p;
    pp_begin(&p);
    pp_emit(&p, pp_tex_lin(0, 0), pp_out(0));
    TRY(bind(&p, &background));

    /* Local optical coordinates plus the moving lens origin give the city sample.
     * Mask zero keeps the background, one refracts, higher indices are rim light. */
    pp_begin(&p);
    pp_emit(&p, pp_tex_lin(0, 1), pp_alu_i(PP_LDU, 2, 0, 0));
    pp_emit(&p, pp_tex_lin(1, 2), pp_alu_i(PP_LDU, 3, 0, 1));
    pp_emit(&p, pp_tex_lin(4, 3), pp_alu_r(PP_ADD, 0, 0, 2));
    pp_emit(&p, pp_nop(), pp_alu_r(PP_ADD, 1, 1, 3));
    pp_emit(&p, pp_tex_reg(5, 0, 0, 1), pp_alu_i(PP_CMPGE, 0, 4, 2));
    pp_emit(&p, pp_nop(), pp_alu_r(PP_SEL, 5, 4, 5));
    pp_emit(&p, pp_nop(), pp_key(4, 0));
    pp_emit(&p, pp_nop(), pp_out(5));
    TRY(bind(&p, &glass));
    for (uint32_t i = 0; i < 3; i++) {
        TRY(core_bind_surface(ctx, glass, i + 1, fields[i]));
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus draw(uint32_t n, bool lens, CoreFence *fence)
{
    CoreRect full = {0, 0, 640, 480};
    CoreFrame frame;
    TRY(core_bind_rows(ctx, background, water[n % 32], 16, 1));
    TRY(core_begin(ctx, &frame));
    TRY(core_begin_bands(&frame, back, 0));
    TRY(core_draw(&frame, background, full));
    if (lens) {
        int32_t x = 208 + 187 * art.sine[(2 * n) % PERIOD] / 1024;
        int32_t y = 124 + 83 * art.sine[(3 * n) % PERIOD] / 1024;
        CoreRect box = {x, y, SIDE, SIDE};
        TRY(core_bind_uniform(ctx, glass, 0, x));
        TRY(core_bind_uniform(ctx, glass, 1, y));
        /* Scroll the wrapping fields so the box starts at local texel (0, 0). */
        TRY(core_bind_uniform(ctx, glass, 16, CONS32_PACK_XY(2 * SIDE - x, 2 * SIDE - y)));
        TRY(core_draw(&frame, glass, box));
    }
    TRY(core_end_bands(&frame));
    return core_submit(&frame, fence);
}

static Cons32DeviceStatus copper(bool enabled)
{
    return enabled ? core_copper_commit(ctx, art.moves, 960) : core_copper_disable(ctx);
}

/* A separate pass lets every effect finish before reading FRAME_COST.
 * Serialising the live loop this way would distort publication cadence. */
static Cons32DeviceStatus benchmark(bool costs)
{
    uint32_t cpu = 0, device = 0, peak = 0;
    CoreFence fence;
    for (uint32_t n = 1; n <= PERIOD; n++) {
        uint32_t before = TimeEdges();
        TRY(draw(n, true, &fence));
        cpu += TimeEdges() - before;
        TRY(core_wait(ctx, fence, costs ? CORE_PUBLISHED : CORE_STARTED, 2000));
        if (costs) {
            uint32_t cost = *CONS32_GFX2_FRAME_COST;
            device += cost;
            if (cost > peak) {
                peak = cost;
            }
        }
    }
    if (costs) {
        Print("LIQUID device %u peak %u\n", device / PERIOD, peak);
    } else {
        TRY(core_wait(ctx, fence, CORE_PUBLISHED, 2000));
        Print("LIQUID %u frames cpu %u\n", PERIOD, cpu / PERIOD);
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus play(const char *mode)
{
    TRY(textures());
    TRY(programs());
    TRY(core_backbuffer(ctx, CORE_RASTER_BACK, &back));
    TRY(core_palette(ctx, 0, 0, art.palette, 256));
    TRY(copper(true));
    CoreFence fence;
    TRY(draw(0, true, &fence));
    bool costs = !strcmp(mode, "cost");
    TRY(core_wait(ctx, fence, costs ? CORE_PUBLISHED : CORE_STARTED, 2000));
    if (costs || !strcmp(mode, "bench")) {
        return benchmark(costs);
    }
    bool lens = true, gradient = true, pause = false;
    for (uint32_t n = 1;;) {
        if (KeyAvail()) {
            int32_t key = GetChar();
            if (key == 'q' || key == 'Q' || key == 3) {
                return CONS32_DEVICE_OK;
            }
            if (key == ' ') {
                pause = !pause;
            }
            if (key == 'c' || key == 'C') {
                gradient = !gradient;
                TRY(copper(gradient));
            }
            if (key == 'g' || key == 'G') {
                lens = !lens;
            }
        }
        if (pause) {
            WaitFrame();
            continue;
        }
        TRY(draw(n, lens, &fence));
        TRY(core_wait(ctx, fence, CORE_STARTED, 2000));
        n++;
    }
}

int main(int argc, char **argv)
{
    if (FileRead("/DEMO/LIQUID.DAT", (uint8_t *)&art, sizeof(art)) != sizeof(art)) {
        Print("Missing or invalid LIQUID.DAT\n");
        return 1;
    }
    Cons32DeviceStatus status = core_open(CORE_640, 0, &ctx);
    if (status == CONS32_DEVICE_OK) {
        status = play(argc > 1 ? argv[1] : "");
        Cons32DeviceStatus closed = core_close(ctx);
        if (status == CONS32_DEVICE_OK) {
            status = closed;
        }
    }
    if (status != CONS32_DEVICE_OK) {
        Print("LIQUID failed %d\n", status);
        return 1;
    }
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
