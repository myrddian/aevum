/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32_draw.h>

#define CHECK(test)                                                                                \
    do {                                                                                           \
        if (!(test)) {                                                                             \
            return __LINE__;                                                                       \
        }                                                                                          \
    } while (0)
#define OK(call) CHECK((call) == CONS32_DEVICE_OK)
#define INVALID(call) CHECK((call) == CONS32_DEVICE_INVALID)

static int check_geometry(CoreContext ctx, CoreFrame *frame, CoreView dst)
{
    CoreRect empty = {0, 0, 0, 4};
    CoreRect huge = {-32768, -32768, 65535, 65535};
    CoreRect negative = {0, 1, -1, 16};
    CoreInk ink = {9, 2, 1, 0};
    CoreView clip;
    CoreRect box = {2, 2, 4, 4};
    OK(core_subview(ctx, dst, box, &clip));
    INVALID(draw_fill(frame, clip, empty, 256, 0));
    INVALID(draw_fill(frame, clip, empty, 0, 4));
    INVALID(draw_fill(frame, clip, negative, 0, 0));
    INVALID(draw_copy(frame, clip, -32769, 0, dst, empty, 0));
    INVALID(draw_expand(frame, dst, 0, 0, clip, empty, ink));
    INVALID(draw_line(frame, clip, 0, 0, 32768, 0, 0, 0));
    OK(draw_fill(frame, clip, empty, 0, 0));
    OK(draw_line(frame, clip, -8, 2, 2, -8, 0, 0));
    /* The two no-ops and all failed calls must leave the view unpinned. */
    OK(core_drop_view(ctx, clip));
    INVALID(draw_key(frame, dst, 0, 0, clip, empty, 0, 0));
    OK(draw_fill(frame, dst, huge, 0x5a, 0));
    return 0;
}

static int check_alias(CoreFrame *frame, CoreView dst, CoreView other, CoreView bits)
{
    CoreRect full = {0, 0, 16, 8};
    CoreRect strip = {1, 0, 7, 1};
    CoreInk ink = {9, 2, 1, 0};
    INVALID(draw_copy(frame, dst, 0, 0, other, full, 0));
    INVALID(draw_key(frame, dst, 0, 0, other, full, 1, 0));
    INVALID(draw_expand(frame, dst, 0, 0, bits, full, ink));
    /* These retained byte ranges do not overlap. */
    OK(draw_expand(frame, dst, -2, 6, bits, strip, ink));
    OK(draw_copy(frame, dst, 0, 7, other, strip, 1));
    OK(draw_key(frame, dst, 1, 0, dst, full, 0x3c, 2));
    OK(draw_copy(frame, dst, -1, 0, dst, full, 3));
    return 0;
}

int test_draw(CoreContext ctx)
{
    CoreSurface surface = {0, 16, 8, 16, 8, CORE_VRAM, 0, 0};
    CoreResource bytes;
    CoreView dst, other, bits;
    CoreFrame frame;
    CoreFence fence;
    OK(core_alloc(ctx, CORE_VRAM, 256, 0, &bytes));
    OK(core_view(ctx, bytes, &surface, &dst));
    surface.stride = 17;
    OK(core_view(ctx, bytes, &surface, &other));
    surface.bpp = 1;
    OK(core_view(ctx, bytes, &surface, &bits));
    OK(core_begin(ctx, &frame));
    int failure = check_geometry(ctx, &frame, dst);
    if (failure) {
        return failure;
    }
    failure = check_alias(&frame, dst, other, bits);
    if (failure) {
        return failure;
    }
    OK(draw_line(&frame, dst, -32768, -32768, 32767, 32767, 1, 1));
    CHECK(core_drop_view(ctx, dst) == CONS32_DEVICE_BUSY);
    OK(core_submit(&frame, &fence));
    OK(core_wait(ctx, fence, CORE_PUBLISHED, 1000));
    INVALID(draw_line(&frame, dst, 2, 3, 4, 5, 6, 0));
    OK(core_release(ctx, bytes));
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
