/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <cons32_math_pp.h>
#include <kernel.h>
#include <string.h>

#define OK(call)                                                                                   \
    do {                                                                                           \
        if ((call) != CONS32_DEVICE_OK) {                                                          \
            return __LINE__;                                                                       \
        }                                                                                          \
    } while (0)
#define ROWS 8

static CoreContext ctx;
static CoreFrame frame;
static CoreBinding bands[ROWS];
static MathTable table, curve;

static int32_t invert(uint32_t index, void *context)
{
    return 255 - (int32_t)index;
}

static int prepare(uint32_t row)
{
    const uint32_t kinds[ROWS] = {MATH_SIN,        MATH_TAN,     MATH_ATAN2, MATH_LENGTH,
                                  MATH_I4_PRODUCT, MATH_GAMMA22, MATH_SIN,   MATH_SIN};
    OK(math_generate(&table, kinds[row]));
    if (row == 6) {
        OK(math_build(&curve, invert, NULL));
        OK(math_compose(&table, &table, &curve));
    }
    if (row == 7) {
        OK(math_generate(&curve, MATH_SMOOTHSTEP));
        OK(math_compose(&table, &table, &curve));
    }
    return 0;
}

static int program(uint32_t row)
{
    uint32_t t = row & 3u;
    CoreProgram code;
    PPProgram p;
    pp_begin(&p);
    pp_emit(&p, pp_nop(), pp_alu_r(PP_LDX, 0, 0, 0));
    pp_emit(&p, pp_nop(), math_remap(0, 0, t));
    pp_emit(&p, pp_nop(), pp_out(0));
    OK(pp_end(&p));
    OK(core_program(ctx, CORE_PP_V1, p.words, p.pairs, &code));
    OK(core_bind(ctx, code, &bands[row]));
    OK(prepare(row));
    if (math_bind(ctx, bands[row], 4, &table) != CONS32_DEVICE_INVALID ||
        math_bind(ctx, bands[row], t, NULL) != CONS32_DEVICE_INVALID) {
        return __LINE__;
    }
    OK(math_bind(ctx, bands[row], t, &table));
    memset(table.bytes, 0, sizeof(table));
    return 0;
}

static int render(void)
{
    CoreView screen;
    CoreFence fence;
    OK(core_backbuffer(ctx, CORE_RASTER_BACK, &screen));
    for (uint32_t row = 0; row < ROWS; row++) {
        int status = program(row);
        if (status) {
            return status;
        }
    }
    OK(core_begin(ctx, &frame));
    OK(core_begin_bands(&frame, screen, 0));
    for (uint32_t row = 0; row < ROWS; row++) {
        CoreRect area = {0, (int32_t)row, 512, 1};
        OK(core_draw(&frame, bands[row], area));
    }
    OK(core_end_bands(&frame));
    OK(core_submit(&frame, &fence));
    OK(core_wait(ctx, fence, CORE_PUBLISHED, 2000));
    while (!EventAvail()) {
        TaskSleep(2);
    }
    GetEvent();
    return 0;
}

int main(void)
{
    OK(core_open(CORE_640, 0, &ctx));
    int error = render();
    OK(core_close(ctx));
    Print("LIBMATH PP %d\n", error);
    return error;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
