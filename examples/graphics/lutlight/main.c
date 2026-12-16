/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <cons32_math_pp.h>
#include <kernel.h>

#define TRY(call)                                                                                  \
    do {                                                                                           \
        Cons32DeviceStatus status = (call);                                                        \
        if (status) {                                                                              \
            return status;                                                                         \
        }                                                                                          \
    } while (0)

static uint8_t shape[640 * 480];
static MathVector normals[256];
static MathTable sine, response, diffuse;
static uint32_t palette[256];
static CoreContext ctx;
static CoreBinding knot;
static CoreView screen;

/* T0 maps a surface normal directly to a palette index. Reserve index zero for the background. */
static void materials(void)
{
    static const uint32_t colors[] = {0x05081a, 0x13173d, 0x34237c, 0x5b49dc, 0x149deb,
                                      0x37e1e2, 0xf7b958, 0xff795f, 0xfff6d4};
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t a = colors[i / 32];
        uint32_t b = colors[i / 32 + 1];
        uint32_t t = i % 32;
        uint32_t color = 0;
        for (uint32_t shift = 0; shift < 24; shift += 8) {
            uint32_t lo = (a >> shift) & 255u;
            uint32_t hi = (b >> shift) & 255u;
            color |= ((lo * (32 - t) + hi * t) / 32) << shift;
        }
        palette[i] = color;
    }
    for (uint32_t i = 1; i < 256; i++) {
        uint32_t angle = i * 8;
        uint32_t tilt = (i / 32 * 64 + 3) / 7;
        int32_t radial = math_sin127(&sine, tilt);
        normals[i].x = radial * math_cos127(&sine, angle) / 127;
        normals[i].y = radial * math_sin127(&sine, angle) / 127;
        normals[i].z = math_cos127(&sine, tilt);
    }
}

static Cons32DeviceStatus prepare(void)
{
    CoreResource vram;
    CoreView view;
    uint32_t done;
    CoreSurface map = {0, 640, 480, 640, 8, CORE_INPUT, CORE_MANAGED, 0};
    TRY(math_generate(&sine, MATH_SIN));
    TRY(math_generate(&response, MATH_SMOOTHSTEP));
    materials();
    TRY(core_palette(ctx, 0, 0, palette, 256));
    TRY(core_backbuffer(ctx, CORE_RASTER_BACK, &screen));
    TRY(core_alloc(ctx, CORE_VRAM, sizeof(shape), 0, &vram));
    TRY(core_upload(ctx, vram, 0, shape, sizeof(shape), &done));
    if (done != sizeof(shape)) {
        return CONS32_DEVICE_IO;
    }
    TRY(core_view(ctx, vram, &map, &view));
    PPProgram p;
    CoreProgram code;
    pp_begin(&p);
    pp_emit(&p, pp_tex_lin(0, 0), math_remap(0, 0, 0));
    pp_emit(&p, pp_nop(), pp_out(0));
    TRY(pp_end(&p));
    TRY(core_program(ctx, CORE_PP_V1, p.words, p.pairs, &code));
    TRY(core_bind(ctx, code, &knot));
    return core_bind_surface(ctx, knot, 0, view);
}

static Cons32DeviceStatus draw(uint32_t phase)
{
    MathVector light;
    light.x = math_cos127(&sine, phase) * 3 / 4;
    light.y = math_sin127(&sine, phase) * 3 / 4;
    light.z = 84;
    TRY(math_diffuse(&diffuse, normals, &light));
    TRY(math_compose(&diffuse, &diffuse, &response));
    /* Keep a little reflected light on the far side of the tube. */
    for (uint32_t i = 1; i < 256; i++) {
        diffuse.bytes[i] = 28 + (diffuse.bytes[i] * 227 + 127) / 255;
    }
    TRY(math_bind(ctx, knot, 0, &diffuse));

    CoreFrame frame;
    CoreFence fence;
    CoreRect full = {0, 0, 640, 480};
    TRY(core_begin(ctx, &frame));
    TRY(core_begin_bands(&frame, screen, 0));
    TRY(core_draw(&frame, knot, full));
    TRY(core_end_bands(&frame));
    TRY(core_submit(&frame, &fence));
    return core_wait(ctx, fence, CORE_PUBLISHED, 2000);
}

static Cons32DeviceStatus play(void)
{
    TRY(prepare());
    uint32_t phase = 0;
    int paused = 0;
    for (;;) {
        TRY(draw(phase));
        do {
            if (KeyAvail()) {
                int32_t key = GetChar();
                if (key == 'q' || key == 'Q' || key == 3) {
                    return CONS32_DEVICE_OK;
                }
                if (key == ' ') {
                    paused = !paused;
                }
            }
            if (paused) {
                WaitFrame();
            }
        } while (paused);
        phase += 2;
    }
}

int main(void)
{
    if (FileRead("/DEMO/LUTLIGHT.DAT", shape, sizeof(shape)) != sizeof(shape)) {
        Print("Missing LUTLIGHT.DAT\n");
        return 1;
    }
    Cons32DeviceStatus status = core_open(CORE_640, 0, &ctx);
    if (!status) {
        status = play();
        Cons32DeviceStatus closed = core_close(ctx);
        if (!status) {
            status = closed;
        }
    }
    if (status) {
        Print("LUTLIGHT failed %d\n", status);
        return 1;
    }
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
