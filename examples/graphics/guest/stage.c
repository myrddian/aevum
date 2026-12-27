/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "stage.h"

#include <aevum_pp.h>

#define HALF 32768u /* 0.5 in the sampler's signed 16.16 matrix */
#define TRY(call)                                                                                  \
    do {                                                                                           \
        AevumDeviceStatus status_ = (call);                                                        \
        if (status_ != AEVUM_DEVICE_OK) {                                                          \
            return status_;                                                                        \
        }                                                                                          \
    } while (0)

AevumDeviceStatus stage_upload(CoreContext ctx, const void *bytes, uint32_t count, CoreResource *out)
{
    uint32_t done = 0;
    TRY(core_alloc(ctx, CORE_VRAM, count, 0, out));
    TRY(core_upload(ctx, *out, 0, (const uint8_t *)bytes, count, &done));
    return done == count ? AEVUM_DEVICE_OK : AEVUM_DEVICE_IO;
}

AevumDeviceStatus stage_tiles(CoreContext ctx, CoreResource art, uint32_t first, uint32_t count,
                               CoreView *out)
{
    CoreSurface tiles = {32u * first, 64, count, 32, 4, CORE_INPUT, CORE_MANAGED, 0};
    return core_view(ctx, art, &tiles, out);
}

AevumDeviceStatus stage_map(CoreContext ctx, const uint16_t *cells, uint32_t columns, uint32_t rows,
                             CoreView *out)
{
    CoreResource memory;
    CoreSurface map = {0, 2u * columns, rows, 2u * columns, 8, CORE_MAP, CORE_MANAGED, 0};
    TRY(stage_upload(ctx, cells, 2u * columns * rows, &memory));
    return core_view(ctx, memory, &map, out);
}

AevumDeviceStatus stage_open(CoreContext ctx, uint32_t width, uint32_t height, DemoStage *stage)
{
    CoreResource memory;
    CoreView texels;
    CoreProgram program;
    PPProgram code;
    CoreSurface surface = {0, width, height, width, 8, CORE_VRAM, 0, 0};
    TRY(core_alloc(ctx, CORE_VRAM, width * height, 0, &memory));
    TRY(core_view(ctx, memory, &surface, &stage->target));
    surface.space = CORE_INPUT;
    surface.flags = CORE_MANAGED;
    TRY(core_view(ctx, memory, &surface, &texels));

    pp_begin(&code);
    pp_emit(&code, pp_tex_aff(0, 0), pp_out(0));
    TRY(pp_end(&code));
    TRY(core_program(ctx, CORE_PP_V1, code.words, code.pairs, &program));
    TRY(core_bind(ctx, program, &stage->twice));
    TRY(core_bind_surface(ctx, stage->twice, 0, texels));
    TRY(core_bind_uniform(ctx, stage->twice, 18, HALF));
    TRY(core_bind_uniform(ctx, stage->twice, 21, HALF));
    CoreRect shown = {0, 0, (int32_t)(2u * width), (int32_t)(2u * height)};
    stage->shown = shown;
    return AEVUM_DEVICE_OK;
}

AevumDeviceStatus stage_show(CoreFrame *frame, CoreView screen, const DemoStage *stage)
{
    TRY(core_begin_bands(frame, screen, 0));
    TRY(core_draw(frame, stage->twice, stage->shown));
    return core_end_bands(frame);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
