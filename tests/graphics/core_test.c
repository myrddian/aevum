/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum_gfxcore.h>
#include <aevum_pp.h>
#include <stddef.h>

#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            return __LINE__;                                                                       \
        }                                                                                          \
    } while (0)
#define OK(x) CHECK((x) == AEVUM_DEVICE_OK)
#define INVALID(x) CHECK((x) == AEVUM_DEVICE_INVALID)

static int programs(CoreContext ctx, CoreProgram *code)
{
    uint32_t words[34] = {0};
    uint32_t counts[] = {1, 8, 9, 16};
    for (uint32_t i = 0; i < 4; i++) {
        OK(core_program(ctx, CORE_PP_V1, words, counts[i], code));
        OK(core_drop_program(ctx, *code));
        INVALID(core_drop_program(ctx, *code));
    }
    *code = 123;
    INVALID(core_program(ctx, 2, words, 1, code));
    CHECK(core_program(ctx, CORE_PP_V1, words, 17, code) == AEVUM_DEVICE_FAULT_UNAVAILABLE);
    INVALID(core_program(ctx, CORE_PP_V1, words, 0, code));
    words[0] = 1;
    INVALID(core_program(ctx, CORE_PP_V1, words, 1, code));
    words[0] = pp_tile_lin(0, 0, 0);
    INVALID(core_program(ctx, CORE_PP_V1, words, 1, code));
    CHECK(*code == 123);
    words[0] = 0;
    words[1] = pp_alu_i(PP_LDU, 1, 0, 0);
    words[3] = pp_out(1);
    OK(core_program(ctx, CORE_PP_V1, words, 2, code));
    return 0;
}

static int capacity(CoreContext ctx, CoreView dst, CoreBinding effect)
{
    CoreFrame frame;
    CoreRect pixel = {0, 0, 1, 1};
    CoreStatus status;
    CoreFence fence;
    OK(core_begin(ctx, &frame));
    OK(core_begin_bands(&frame, dst, 0));
    uint32_t i = 0;
    while (i < 256 && core_draw(&frame, effect, pixel) == AEVUM_DEVICE_OK) {
        i++;
    }
    CHECK(i && i < 256);
    CHECK(core_draw(&frame, effect, pixel) == AEVUM_DEVICE_NO_SPACE);
    OK(core_status(ctx, &status));
    CHECK(status.budget && status.required > status.available);
    OK(core_end_bands(&frame));
    OK(core_submit(&frame, &fence));
    OK(core_wait(ctx, fence, CORE_PUBLISHED, 1000));
    return 0;
}

static int lists(CoreContext ctx, CoreView dst, CoreBinding effect)
{
    CoreFrame frame;
    CoreList list[4], spare = 98;
    CoreFence fence;
    CoreRect pixel = {0, 0, 1, 1};
    for (uint32_t i = 0; i < 4; i++) {
        OK(core_begin(ctx, &frame));
        OK(core_begin_bands(&frame, dst, i));
        INVALID(core_compile(&frame, &spare));
        OK(core_draw(&frame, effect, pixel));
        OK(core_end_bands(&frame));
        OK(core_compile(&frame, &list[i]));
        if (i == 3) {
            CHECK(core_compile(&frame, &spare) == AEVUM_DEVICE_NO_SPACE);
            CHECK(spare == 98);
        }
        OK(core_discard(&frame));
    }
    INVALID(core_submit_list(ctx, 0, &fence));
    INVALID(core_submit_list(ctx, list[0], NULL));
    for (uint32_t i = 0; i < 4; i++) {
        OK(core_submit_list(ctx, list[i], &fence));
        OK(core_wait(ctx, fence, CORE_PUBLISHED, 1000));
        OK(core_submit_list(ctx, list[i], &fence));
        OK(core_wait(ctx, fence, CORE_PUBLISHED, 1000));
    }
    OK(core_drop_view(ctx, dst));
    for (uint32_t i = 0; i < 4; i++) {
        INVALID(core_submit_list(ctx, list[i], &fence));
        OK(core_drop_list(ctx, list[i]));
        INVALID(core_drop_list(ctx, list[i]));
    }
    return 0;
}

int test_core(CoreContext ctx)
{
    uint32_t moves[] = {AEVUM_COPPER_MOVE(1, AEVUM_COPPER_RASTER_RGB(1)), 0x234567,
                        AEVUM_COPPER_MOVE(0, AEVUM_COPPER_RASTER_RGB(1)), 0xabcdef};
    INVALID(core_copper_commit(0, moves, 1));
    INVALID(core_copper_disable(0));
    INVALID(core_copper_commit(ctx, moves, 2));
    OK(core_copper_commit(ctx, moves, 1));
    OK(core_copper_disable(ctx));
    CoreProgram code;
    int failed = programs(ctx, &code);
    if (failed) {
        return failed;
    }
    CoreBinding effect;
    CoreResource bytes;
    CoreSurface s = {0, 16, 8, 16, 8, CORE_VRAM, 0, 0};
    CoreView dst;
    CoreFrame frame, other;
    CoreFence fence = 123;
    CoreRect area = {-2, -2, 18, 10};
    OK(core_alloc(ctx, CORE_VRAM, 128, 0, &bytes));
    INVALID(core_fits(ctx, 0, NULL, 0));
    CHECK(core_fits(ctx, 0x800000, NULL, 0) == AEVUM_DEVICE_NO_SPACE);
    OK(core_fits(ctx, 0x800000 - 128, &bytes, 1));
    OK(core_view(ctx, bytes, &s, &dst));
    OK(core_bind(ctx, code, &effect));
    CHECK(core_drop_program(ctx, code) == AEVUM_DEVICE_BUSY);
    INVALID(core_bind_uniform(ctx, effect, 28, 0));
    INVALID(core_bind_rows(ctx, effect, dst, 0, 1));
    INVALID(core_bind_remap(ctx, effect, 4, NULL));
    OK(core_begin(ctx, &frame));
    CHECK(core_begin(ctx, &other) == AEVUM_DEVICE_BUSY);
    INVALID(core_draw(&frame, effect, area));
    INVALID(core_end_bands(&frame));
    OK(core_begin_bands(&frame, dst, 3));
    INVALID(core_begin_bands(&frame, dst, 3));
    INVALID(core_submit(&frame, &fence));
    CHECK(fence == 123);
    OK(core_draw(&frame, effect, area));
    CHECK(core_release(ctx, bytes) == AEVUM_DEVICE_BUSY);
    OK(core_discard(&frame));
    INVALID(core_discard(&frame));
    failed = capacity(ctx, dst, effect);
    if (failed) {
        return failed;
    }
    failed = lists(ctx, dst, effect);
    if (failed) {
        return failed;
    }
    OK(core_drop_binding(ctx, effect));
    INVALID(core_bind_uniform(ctx, effect, 0, 2));
    OK(core_drop_program(ctx, code));
    OK(core_release(ctx, bytes));
    INVALID(core_fits(ctx, 4, &bytes, 1));
    INVALID(core_view_info(ctx, dst, &s));
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
