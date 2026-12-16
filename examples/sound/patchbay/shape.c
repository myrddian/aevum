// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "bay.h"
#include <cons32_pp.h>

/* Each column is one phase. Row zero is the DSP table, later cycles
 * lose both phase distortion and amplitude for the GUS one-shot. */
static uint32_t points[128], result[4096];
static CoreResource source;
static CoreBinding warp;
static CoreView dest;
uint32_t pluck;

Cons32DeviceStatus prepare(void)
{
    CoreSurface a = {0, 512, 1, 512, 8, CORE_INPUT, CORE_MANAGED, 0};
    CoreSurface b = {0, 512, 32, 512, 8, CORE_VRAM, 0, 0};
    CoreResource samples;
    CoreView in;
    PPProgram p;
    CoreProgram code;
    pp_begin(&p);
    pp_emit_r(&p, 0, PP_LDX, 1, 0, 0);
    pp_emit_r(&p, 0, PP_LDY, 2, 0, 0);
    pp_emit_i(&p, 0, PP_XOR, 2, 2, 31);
    pp_emit_r(&p, 0, PP_MUL16, 2, 2, 2);
    pp_emit_i(&p, 0, PP_LDU, 3, 0, 0);
    pp_emit_r(&p, 0, PP_MUL16, 3, 3, 2);
    pp_emit_i(&p, 0, PP_SHR, 3, 3, 7);
    pp_emit_i(&p, 0, PP_MUL16, 4, 1, 3);
    pp_emit_i(&p, 0, PP_AND, 4, 4, 511);
    /* Scale the unsigned texture and subtract its centre after MUL16. */
    pp_emit_r(&p, pp_tex_reg(5, 0, 4, 0), PP_MUL16, 5, 5, 3);
    pp_emit_i(&p, 0, PP_SHL, 4, 3, 7);
    pp_emit_r(&p, 0, PP_SUB, 5, 5, 4);
    pp_emit_i(&p, 0, PP_SAR, 5, 5, 7);
    pp_emit_r(&p, 0, PP_ADD, 1, 1, 5);
    pp_emit_i(&p, 0, PP_AND, 1, 1, 511);
    pp_emit_r(&p, pp_tex_reg(5, 0, 1, 0), PP_MUL16, 5, 5, 2);
    pp_emit_i(&p, 0, PP_SHL, 4, 2, 7);
    pp_emit_r(&p, 0, PP_SUB, 5, 5, 4);
    pp_emit_i(&p, 0, PP_SAR, 5, 5, 10);
    pp_result(&p, 5);
    TRY(pp_end(&p));
    TRY(core_program(ctx, CORE_PP_V1, p.words, p.pairs, &code));
    TRY(core_alloc(ctx, CORE_VRAM, sizeof(points), 0, &source));
    TRY(core_alloc(ctx, CORE_VRAM, sizeof(result), 0, &samples));
    TRY(core_view(ctx, source, &a, &in));
    TRY(core_view(ctx, samples, &b, &dest));
    TRY(core_bind(ctx, code, &warp));
    return core_bind_surface(ctx, warp, 0, in);
}

Cons32DeviceStatus generate(void)
{
    CoreFrame frame;
    uint8_t *src = (uint8_t *)points;
    int8_t *samples = (int8_t *)result;
    for (int i = 0; i < 512; i++) {
        int p = i >> 5, f = i & 31;
        int value = patch.point[p]*(32-f) + patch.point[(p+1)&15]*f;
        src[i] = 128 + value*7/32;
    }
    TRY(core_upload(ctx, source, 0, src, sizeof(points), NULL));
    TRY(core_bind_uniform(ctx, warp, 0, patch.knob[WARP]));
    TRY(core_begin(ctx, &frame));
    TRY(core_compute(&frame, dest, warp, 8));
    TRY(core_readback(&frame, 0, sizeof(result), result));
    /* Centre the custom oscillator even if the user draws a biased shape. */
    int mean = 0;
    for (int i = 0; i < 512; i++) {
        mean += samples[i];
    }
    for (int i = 0; i < 512; i++) {
        int base = 8+512+256+i;
        image[base] = ((int)sine[i]-128)*172;
        image[base+512] = (samples[i] - mean/512)*145;
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus sample_upload(void)
{
    if (pluck) {
        TRY(snd_sample_free(pluck));
        pluck = 0;
    }
    return snd_sample_upload((uint8_t *)result, sizeof(result), SND_SAMPLE_S8, &pluck);
}
