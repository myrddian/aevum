/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "glow.h"

#include <stdbool.h>

#define CIRCUIT_PERIOD 64

static CoreBinding velvet, sky, type, metal, tunnel, road, plasma, prism, lens;
static CoreView circuit[CIRCUIT_PERIOD];
static CoreRect window = {0, 60, 640, 360};
static int32_t shutter;

static Cons32DeviceStatus finish(PPProgram *p, CoreBinding *b, uint32_t field)
{
    CoreProgram code;
    TRY(pp_end(p));
    TRY(core_program(ctx, CORE_PP_V1, p->words, p->pairs, &code));
    TRY(core_bind(ctx, code, b));
    return core_bind_surface(ctx, *b, 0, view[field]);
}

/* A wrapping subview supplies the vertical phase of the circuit. Pair the
 * horizontal offset with the two affine reads and OUT with the dependent read. */
static Cons32DeviceStatus circuit_program(CoreBinding *b, uint32_t base)
{
    PPProgram p;
    pp_begin(&p);
    pp_emit(&p, pp_tex_aff(0, 0), pp_alu_i(PP_LDU, 2, 0, 0));
    pp_emit(&p, pp_tex_aff(1, 1), pp_alu_r(PP_ADD, 0, 0, 2));
    pp_emit(&p, pp_tex_reg(3, 2, 0, 1), pp_out(3));
    TRY(finish(&p, b, base));
    return core_bind_surface(ctx, *b, 1, view[base + 1]);
}

static Cons32DeviceStatus scroll_circuit(CoreBinding b, uint32_t u, uint32_t v)
{
    TRY(uniform(b, 0, u));
    return core_bind_surface(ctx, b, 2, circuit[v % CIRCUIT_PERIOD]);
}

/* Two optical maps address a third texture. U0 and U1 move the material
 * independently of the transform used to read the coordinate fields. */
static Cons32DeviceStatus mapped(CoreBinding *b, uint32_t base, uint32_t texture)
{
    PPProgram p;
    pp_begin(&p);
    pp_emit(&p, pp_tex_aff(0, 0), pp_alu_i(PP_LDU, 2, 0, 0));
    pp_emit(&p, pp_tex_aff(1, 1), pp_alu_i(PP_LDU, 3, 0, 1));
    pp_emit(&p, pp_tex_aff(4, 3), pp_alu_r(PP_ADD, 0, 0, 2));
    pp_emit(&p, pp_nop(), pp_alu_r(PP_ADD, 1, 1, 3));
    if (base == GLASS_U) {
        pp_emit(&p, pp_tex_reg(5, 2, 0, 1), pp_alu_i(PP_CMPGE, 0, 4, 2));
        pp_emit(&p, pp_nop(), pp_alu_r(PP_SEL, 5, 4, 5));
        pp_emit(&p, pp_nop(), pp_key(4, 0));
    } else {
        pp_emit(&p, pp_tex_reg(5, 2, 0, 1), pp_key(4, 0));
        pp_emit(&p, pp_tex_lin(6, 4), pp_alu_r(PP_SEL, 6, 6, 7));
        pp_emit(&p, pp_nop(), pp_alu_i(PP_LDU, 7, 0, 2));
        pp_emit(&p, pp_nop(), pp_alu_r(PP_CMPLT, 0, 7, 6));
    }
    pp_emit(&p, pp_nop(), pp_out(5));
    TRY(finish(&p, b, base));
    TRY(core_bind_surface(ctx, *b, 1, view[base + 1]));
    TRY(core_bind_surface(ctx, *b, 2, view[texture]));
    TRY(core_bind_surface(ctx, *b, 3, view[base + 2]));
    if (base == LOGO_U) {
        TRY(core_bind_surface(ctx, *b, 4, view[WAVES]));
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus effects(void)
{
    PPProgram p;
    pp_begin(&p);
    pp_emit(&p, pp_tex_aff(0, 0), pp_out(0));
    TRY(finish(&p, &sky, STARS));
    uint8_t ink[256];
    for (uint32_t i = 0; i < 256; i++) {
        ink[i] = 3 + (i % 32) / 5;
    }
    pp_begin(&p);
    pp_emit(&p, pp_tex_aff(0, 0), pp_alu_i(PP_REMAP, 0, 0, 0));
    pp_emit(&p, pp_nop(), pp_out(0));
    TRY(finish(&p, &velvet, WAVES));
    TRY(core_bind_remap(ctx, velvet, 0, ink));
    pp_begin(&p);
    pp_emit(&p, pp_tex_aff(0, 0), pp_key(0, 0));
    pp_emit(&p, pp_nop(), pp_out(0));
    TRY(finish(&p, &type, CAPTIONS));
    pp_begin(&p);
    pp_emit(&p, pp_tex_aff(0, 0), pp_alu_i(PP_LDU, 1, 0, 0));
    pp_emit(&p, pp_nop(), pp_key(0, 0));
    pp_emit(&p, pp_nop(), pp_alu_r(PP_ADD, 0, 0, 1));
    pp_emit(&p, pp_nop(), pp_out(0));
    TRY(finish(&p, &prism, FACET));
    pp_begin(&p);
    pp_emit(&p, pp_tex_aff(0, 0), pp_alu_i(PP_LDU, 2, 0, 0));
    pp_emit(&p, pp_tex_lin(1, 0), pp_alu_r(PP_ADD, 0, 0, 1));
    pp_emit(&p, pp_nop(), pp_alu_r(PP_ADD, 0, 0, 2));
    pp_emit(&p, pp_nop(), pp_alu_i(PP_REMAP, 0, 0, 0));
    pp_emit(&p, pp_nop(), pp_out(0));
    TRY(finish(&p, &plasma, WAVES));
    /* Wrap the sum and select the 64-colour ramp in one PP instruction. */
    for (uint32_t i = 0; i < 256; i++) {
        ink[i] = 96 + (i & 63);
    }
    TRY(core_bind_remap(ctx, plasma, 0, ink));
    TRY(mapped(&metal, LOGO_U, CHROME));
    for (int32_t y = 0; y < CIRCUIT_PERIOD; y++) {
        CoreRect tile = {0, y, CIRCUIT_PERIOD, CIRCUIT_PERIOD};
        TRY(core_subview(ctx, view[CIRCUIT], tile, &circuit[y]));
    }
    TRY(circuit_program(&tunnel, ANGLE));
    TRY(circuit_program(&road, ROAD_U));
    return mapped(&lens, GLASS_U, CITY);
}

Cons32DeviceStatus uniform(CoreBinding b, uint32_t i, uint32_t value)
{
    return core_bind_uniform(ctx, b, i, value);
}

Cons32DeviceStatus paint(CoreBinding b, CoreRect area)
{
    int32_t top = 60 + shutter, bottom = 420 - shutter;
    if (area.y < top) {
        area.h -= top - area.y;
        area.y = top;
    }
    if (area.y + area.h > bottom) {
        area.h = bottom - area.y;
    }
    return area.h > 0 ? core_draw(&frame, b, area) : CONS32_DEVICE_OK;
}

/* Anchor the optical field at (x,y). Coefficients are signed 16.16. */
static Cons32DeviceStatus matrix(CoreBinding b, int32_t a, int32_t c, int32_t x, int32_t y,
                                 int32_t u, int32_t v)
{
    TRY(uniform(b, 18, a));
    TRY(uniform(b, 19, -c));
    TRY(uniform(b, 20, c));
    TRY(uniform(b, 21, a));
    TRY(uniform(b, 22, ((uint32_t)u << 16) - a * x + c * y));
    return uniform(b, 23, ((uint32_t)v << 16) - c * x - a * y);
}

static Cons32DeviceStatus title(uint32_t t, int32_t y, uint32_t dissolve)
{
    CoreRect banner = {32, y, 576, 112};
    TRY(matrix(metal, 32768, 0, 32, y, 0, 0));
    TRY(uniform(metal, 0, t));
    TRY(uniform(metal, 1, t / 3 + 2 * (30 - t % 30) / 5));
    TRY(uniform(metal, 2, dissolve));
    return paint(metal, banner);
}

static Cons32DeviceStatus caption(uint32_t i, int32_t y)
{
    CoreRect r = {96, y, 448, 24};
    TRY(core_bind_surface(ctx, type, 0, view[CAPTIONS + i]));
    TRY(matrix(type, 32768, 0, r.x, r.y, 0, 0));
    return paint(type, r);
}

static Cons32DeviceStatus backdrop(uint32_t field, int32_t x, int32_t y)
{
    TRY(core_bind_surface(ctx, sky, 0, view[field]));
    TRY(matrix(sky, 32768, 0, 0, 60, x, y));
    return paint(sky, window);
}

static Cons32DeviceStatus flight(uint32_t t)
{
    int32_t a = 32000 + wave(t * 2) * 5;
    TRY(matrix(tunnel, a, wave(t) * 8, 320, 240, 160 + wave(2 * t) / 36, 90 + wave(3 * t) / 42));
    TRY(scroll_circuit(tunnel, t / 2 + wave(t * 3) / 23, 0u - (t * 2 + (t % 30) / 3)));
    return paint(tunnel, window);
}

static Cons32DeviceStatus waterfront(uint32_t t, bool ocean)
{
    uint32_t pan = t / (ocean ? 5 : 2);
    TRY(core_bind_rows(ctx, sky, view[RIPPLES + (t / 2) % 16], 19, 1));
    TRY(backdrop(CITY, pan, 0));
    TRY(core_bind_rows(ctx, sky, 0, 0, 0));
    if (!ocean) {
        CoreRect lower = {0, 312, 640, 108};
        TRY(matrix(road, 32768, 0, 0, 312, wave(t * 3) / 34, 0));
        TRY(scroll_circuit(road, wave(t * 2) / 23, t * 3));
        return paint(road, lower);
    }
    int32_t x = 208 + wave(t * 2) * 182 / 1024;
    int32_t y = 126 + wave(t * 3) * 59 / 1024;
    CoreRect sphere = {x, y, 224, 224};
    TRY(matrix(lens, 32768, 0, x, y, 0, 0));
    TRY(uniform(lens, 0, pan + x / 2));
    TRY(uniform(lens, 1, (y - 60) / 2));
    return paint(lens, sphere);
}

static Cons32DeviceStatus patterns(uint32_t t)
{
    int32_t zoom = 30 + wave(t * 2) / 82 + (30 - (int32_t)(t % 30)) / 4;
    TRY(matrix(plasma, zoom * wave(t + 256), zoom * wave(t), 320, 240, 128, 128));
    TRY(uniform(plasma, 16, CONS32_PACK_XY(t, t / 2)));
    TRY(uniform(plasma, 0, t / 2));
    return paint(plasma, window);
}

Cons32DeviceStatus scene(uint32_t section, uint32_t t, uint32_t remaining)
{
    uint32_t edge = t < remaining ? t : remaining;
    shutter = edge < 18 ? 180 - 10 * edge : 0;
    if (section == 7) {
        static const uint32_t mix[] = {2, 4, 5, 3, 6, 1, 2, 5};
        section = mix[(t / (remaining > 480 ? 60 : 30)) % 8];
    }
    switch (section) {
    case 0:
        TRY(backdrop(STARS, t / 5, t / 9));
        if (t > 180) {
            TRY(title(t, 185 + wave(t * 2) / 67, t < 360 ? (360 - t) * 2 / 3 : 0));
        }
        return caption(t < 480 ? 0 : 1, t < 180 ? 227 : 332);
    case 1:
        TRY(matrix(velvet, 28 * wave(t + 256), 28 * wave(t), 320, 240, t / 2, 128));
        TRY(paint(velvet, window));
        return title(t, 182 + wave(t * 3) / 19, 0);
    case 2:
        return flight(t);
    case 3:
    case 6:
        return waterfront(t, section == 6);
    case 4:
        return patterns(t * 2);
    case 5:
        TRY(backdrop(STARS, t / 3, 0));
        return crystal(t, prism);
    default:
        TRY(backdrop(STARS, t / 6, -((int32_t)t / 8)));
        TRY(title(t, 155, remaining < 300 ? (300 - remaining) / 2 : 0));
        return caption(2 + t / 240, 302);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
