// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cons32_gfxcore.h>
#include <cons32_pp.h>
#include <string.h>

#define OK(call) do { if ((call) != CONS32_DEVICE_OK) return __LINE__; } while (0)

static PPProgram p;

/* A prepared 256-pair pass must retain the whole constant length across
 * another recording. Reusing it adds a fresh uniform slot only. */
static int reuse(CoreContext ctx, CoreView input, CoreView output, CoreView copy, CoreBinding first)
{
    CoreProgram program;
    CoreBinding second;
    pp_begin(&p);
    pp_emit_i(&p, pp_tex_lin(15, 0), PP_ADD, 8, 15, 1);
    for (uint32_t i = 1; i < 255; i++) {
        pp_emit(&p, 0, 0);
    }
    pp_result(&p, 8);
    OK(pp_end(&p));
    OK(core_program(ctx, CORE_PP_V1, p.words, p.pairs, &program));
    OK(core_bind(ctx, program, &second));
    OK(core_bind_surface(ctx, second, 0, input));
    CoreFrame frame;
    CoreList list;
    CoreMeasure before, after;
    OK(core_begin(ctx, &frame));
    if (core_compute(&frame, output, second, 8) != CONS32_DEVICE_INVALID) {
        return __LINE__;
    }
    OK(core_compute(&frame, copy, second, 8));
    OK(core_measure(&frame, &before));
    OK(core_compile(&frame, &list));
    OK(core_discard(&frame));
    OK(core_begin(ctx, &frame));
    OK(core_compute(&frame, output, first, 16));
    OK(core_discard(&frame));
    OK(core_begin_list(ctx, list, &frame));
    OK(core_compute(&frame, copy, second, 8));
    OK(core_measure(&frame, &after));
    if (before.data_slots != 33 || after.data_slots != 34) {
        return __LINE__;
    }
    uint8_t bytes[30];
    OK(core_readback(&frame, 0, 30, bytes));
    for (uint32_t i = 0; i < 30; i++) {
        if (bytes[i] != (i % 2 ? 2 : (uint8_t)(256 - i % 10 / 2))) {
            return __LINE__;
        }
    }
    OK(core_begin_list(ctx, list, &frame));
    /* The prior pass reads output. This pass overwrites it without using S0. */
    OK(core_compute(&frame, output, first, 16));
    OK(core_readback(&frame, 0, 30, bytes));
    OK(core_drop_list(ctx, list));
    return bytes[0] != 255 || bytes[1] != 1 ? __LINE__ : 0;
}

/* Exercise all tail sizes, both sides of the 16-word FIFO boundary
 * and repeated bursts. Padding between rows is not part of the stream. */
static int download_ranges(CoreContext ctx)
{
    static const uint32_t lengths[] = {1, 2, 3, 4, 63, 64, 65, 130, 511, 512};
    CoreResource storage;
    CoreView output;
    CoreSurface rows = {0, 130, 4, 132, 8, CORE_VRAM, 0, 0};
    OK(core_alloc(ctx, CORE_VRAM, 528, 0, &storage));
    OK(core_view(ctx, storage, &rows, &output));
    pp_begin(&p);
    pp_emit_r(&p, 0, PP_LDX, 1, 0, 0);
    pp_result(&p, 1);
    OK(pp_end(&p));
    CoreProgram program;
    CoreBinding binding;
    OK(core_program(ctx, CORE_PP_V1, p.words, p.pairs, &program));
    OK(core_bind(ctx, program, &binding));
    uint32_t result[132];
    uint8_t *bytes = (uint8_t *)result;
    for (uint32_t n = 0; n < sizeof(lengths) / sizeof(lengths[0]); n++) {
        CoreFrame frame;
        uint32_t offset = 4 + (n & 3);
        uint32_t first = 3 - (n & 3);
        memset(bytes, 0xa5, sizeof(result));
        OK(core_begin(ctx, &frame));
        OK(core_compute(&frame, output, binding, 8));
        OK(core_readback(&frame, first, lengths[n], bytes + offset));
        for (uint32_t i = 0; i < sizeof(result); i++) {
            uint32_t expected = 0xa5;
            if (i >= offset && i < offset + lengths[n]) {
                expected = (first + i - offset) % 130;
            }
            if (bytes[i] != expected) {
                return __LINE__;
            }
        }
    }
    return 0;
}

/* Run two jobs through the installed libraries without a presentation.
 * The odd subrange starts and ends inside a halfword and crosses row padding. */
int test_compute(CoreContext ctx)
{
    CoreResource storage;
    CoreView lut, output, input, copy;
    CoreSurface table = {0, 256, 1, 256, 8, CORE_VRAM, 0, 0};
    CoreSurface padded = {256, 10, 3, 12, 8, CORE_VRAM, 0, 0};
    CoreSurface managed = {256, 10, 3, 12, 8, CORE_INPUT, CORE_MANAGED, 0};
    uint8_t values[256], result[32];
    for (uint32_t i = 0; i < 256; i++) {
        values[i] = (uint8_t)(255 - i);
    }
    OK(core_alloc(ctx, CORE_VRAM, 328, 0, &storage));
    OK(core_view(ctx, storage, &table, &lut));
    OK(core_view(ctx, storage, &padded, &output));
    padded.offset = 292;
    OK(core_view(ctx, storage, &padded, &copy));
    OK(core_view(ctx, storage, &managed, &input));
    OK(core_upload(ctx, storage, 0, values, 256, 0));
    pp_begin(&p);
    pp_emit_r(&p, 0, PP_LDX, 15, 0, 0);
    pp_emit_i(&p, 0, PP_REMAP, 8, 15, 3);
    pp_emit(&p, 0, pp_repeat(16));
    pp_emit(&p, 0, pp_repeat(16));
    pp_emit_i(&p, 0, PP_ADD, 8, 8, 1);
    pp_emit(&p, 0, pp_endrep());
    pp_emit(&p, 0, pp_endrep());
    pp_result(&p, 8);
    OK(pp_end(&p));
    CoreProgram program;
    CoreBinding binding;
    OK(core_program(ctx, CORE_PP_V1, p.words, p.pairs, &program));
    OK(core_bind(ctx, program, &binding));
    OK(core_bind_table(ctx, binding, 3, lut));
    for (uint32_t n = 0; n < 2; n++) {
        CoreFrame frame;
        OK(core_begin(ctx, &frame));
        OK(core_compute(&frame, output, binding, 16));
        if (core_readback(&frame, 1, 30, result) != CONS32_DEVICE_INVALID) {
            return __LINE__;
        }
        OK(core_readback(&frame, n, 30 - 2 * n, result + n));
        for (uint32_t i = n; i < 30 - n; i++) {
            if (result[i] != (i % 2 ? 1 : 255 - i % 10 / 2)) {
                return __LINE__;
            }
        }
    }
    CoreFrame frame;
    CoreMeasure measure;
    OK(core_begin(ctx, &frame));
    OK(core_compute(&frame, output, binding, 16));
    OK(core_measure(&frame, &measure));
    OK(core_palette_load(&frame, lut, 1));
    if (measure.vram_bytes != 286 || core_readback(&frame, 0, 30, result) != CONS32_DEVICE_INVALID) {
        return __LINE__;
    }
    OK(core_discard(&frame));
    OK(reuse(ctx, input, output, copy, binding));
    return download_ranges(ctx);
}
