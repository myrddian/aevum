// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gravitas.h"
#include <cons32_pp.h>

/* One lane owns a body. R1/R2 hold its position minus 128. R3 visits
 * every source. Swapping the coordinates of the same force map gives
 * the second component. Equal positions contribute zero after debias. */
Cons32DeviceStatus force_kernel(CoreProgram *code)
{
    PPProgram p;
    pp_begin(&p);
    pp_emit_i(&p, pp_tex_lin(1, 0), PP_SUB, 1, 1, 128);
    pp_emit_i(&p, pp_tex_lin(2, 1), PP_SUB, 2, 2, 128);
    pp_emit(&p, 0, pp_repeat(N));
    pp_emit_r(&p, pp_tex_reg(4, 0, 3, 0), PP_SUB, 4, 4, 1);
    pp_emit_r(&p, pp_tex_reg(5, 1, 3, 0), PP_SUB, 5, 5, 2);
    pp_emit_r(&p, pp_tex_reg(6, 2, 4, 5), PP_ADD, 8, 8, 6);
    pp_emit_r(&p, pp_tex_reg(7, 2, 5, 4), PP_ADD, 9, 9, 7);
    pp_emit_i(&p, 0, PP_ADD, 3, 3, 1);
    pp_emit(&p, 0, pp_endrep());
    pp_emit_i(&p, 0, PP_SUB, 8, 8, N * 128);
    pp_emit_i(&p, 0, PP_SUB, 9, 9, N * 128);
    pp_emit_i(&p, 0, PP_AND, 8, 8, 65535);
    pp_emit_i(&p, 0, PP_SHL, 9, 9, 16);
    pp_emit_r(&p, 0, PP_OR, 8, 8, 9);
    pp_result(&p, 8);
    TRY(pp_end(&p));
    return core_program(ctx, CORE_PP_V1, p.words, p.pairs, code);
}


/* Each axis has one row of 128 words. The low 18 bits are unsigned Q8
 * position. The high 14 bits are signed Q8 velocity. A projection flattens
 * both rows to a single 256-byte vector, x first. */
Cons32DeviceStatus project_kernel(CoreProgram *code, bool bins)
{
    PPProgram p;
    pp_begin(&p);
    pp_emit_r(&p, 0, PP_LDX, 1, 0, 0);
    pp_emit_i(&p, 0, PP_SHR, 2, 1, 7);
    pp_emit_i(&p, 0, PP_AND, 1, 1, 127);
    pp_emit_i(&p, 0, PP_SHL, 1, 1, 2);
    pp_emit_i(&p, 0, PP_ADD, 1, 1, 1);
    if (numeric_tex) {
        pp_emit(&p, pp_numeric(pp_tex_reg(3, 0, 1, 2), PP_TEX16), 0);
    } else {
        pp_load_le(&p, 3, 0, 1, 2, 4, 16);
    }
    pp_emit_i(&p, 0, PP_AND, 3, 3, 1023);
    /* Exact unsigned division by five (force) or three (display). */
    pp_emit_i(&p, 0, PP_MUL16, 3, 3, bins ? 52429 : 43691);
    pp_emit_i(&p, 0, PP_SHR, 3, 3, bins ? 18 : 17);
    pp_result(&p, 3);
    TRY(pp_end(&p));
    return core_program(ctx, CORE_PP_V1, p.words, p.pairs, code);
}

/* R1 body index, R2 axis, R3 old state, R4 force, R5/R6 bin x/y.
 * Each well supplies its two bin coordinates and mass in three uniforms. */
static void add_well(PPProgram *p, uint32_t u)
{
    pp_emit_i(p, 0, PP_LDU, 7, 0, u);
    pp_emit_i(p, 0, PP_LDU, 8, 0, u + 1);
    pp_emit_r(p, 0, PP_SUB, 7, 7, 5);
    pp_emit_r(p, 0, PP_SUB, 8, 8, 6);
    pp_emit_i(p, 0, PP_CMPEQ, 0, 2, 0);
    pp_emit_r(p, 0, PP_SEL, 9, 7, 8);
    pp_emit_r(p, 0, PP_SEL, 10, 8, 7);
    pp_emit_i(p, pp_tex_reg(11, 3, 9, 10), PP_LDU, 12, 0, u + 2);
    pp_emit_r(p, 0, PP_MUL16, 11, 11, 12);
    pp_emit_i(p, 0, PP_SHL, 12, 12, 7);
    pp_emit_r(p, 0, PP_SUB, 11, 11, 12);
    pp_emit_r(p, 0, PP_ADD, 4, 4, 11);
}

static void acceleration(PPProgram *p)
{
    pp_emit_r(p, 0, PP_LDX, 1, 0, 0);
    pp_emit_r(p, 0, PP_LDY, 2, 0, 0);
    pp_emit_i(p, 0, PP_SHL, 7, 1, 2);
    if (numeric_tex) {
        pp_emit(p, pp_numeric(pp_tex_reg(3, 0, 7, 2), PP_TEX32), 0);
    } else {
        pp_load_le(p, 3, 0, 7, 2, 8, 32);
    }
    pp_emit_r(p, 0, PP_ADD, 7, 7, 2);
    pp_emit_r(p, 0, PP_ADD, 7, 7, 2);
    if (numeric_tex) {
        pp_emit(p, pp_numeric(pp_tex_reg(4, 1, 7, 0), PP_TEX16S), 0);
    } else {
        pp_load_le(p, 4, 1, 7, 0, 8, 16);
        pp_emit_i(p, 0, PP_SHL, 4, 4, 16);
        pp_emit_i(p, 0, PP_SAR, 4, 4, 16);
    }
    pp_emit_i(p, pp_tex_reg(5, 2, 1, 0), PP_SUB, 5, 5, 128);
    pp_emit_i(p, 0, PP_ADD, 1, 1, N);
    pp_emit_i(p, pp_tex_reg(6, 2, 1, 0), PP_SUB, 6, 6, 128);
    for (uint32_t i = 0; i < 3; i++) {
        add_well(p, i * 3);
    }
    /* Divide magnitude by 24 and restore sign for C truncation toward zero. */
    pp_emit_r(p, 0, PP_SUB, 5, 0, 4);
    pp_emit_r(p, 0, PP_MAX, 5, 4, 5);
    pp_emit_i(p, 0, PP_SHR, 5, 5, 3);
    pp_emit_i(p, 0, PP_MUL16, 5, 5, 43691);
    pp_emit_i(p, 0, PP_SHR, 5, 5, 17);
    pp_emit_r(p, 0, PP_SUB, 6, 0, 5);
    pp_emit_i(p, 0, PP_CMPLT, 0, 4, 0);
    pp_emit_r(p, 0, PP_SEL, 4, 6, 5);
}

Cons32DeviceStatus drift_kernel(CoreProgram *code)
{
    PPProgram p;
    pp_begin(&p);
    acceleration(&p);
    pp_emit_i(&p, 0, PP_SAR, 5, 3, 18);
    pp_emit_r(&p, 0, PP_ADD, 5, 5, 4);
    pp_emit_i(&p, 0, PP_MIN, 5, 5, 3200);
    pp_emit_i(&p, 0, PP_SUB, 6, 0, 3200);
    pp_emit_r(&p, 0, PP_MAX, 5, 5, 6);
    pp_emit_i(&p, 0, PP_SHL, 3, 3, 14);
    pp_emit_i(&p, 0, PP_SHR, 3, 3, 14);
    pp_emit_r(&p, 0, PP_ADD, 3, 3, 5);
    pp_emit_i(&p, 0, PP_CMPEQ, 0, 2, 0);
    pp_emit_i(&p, 0, PP_LDI, 6, 0, 22);
    pp_emit_i(&p, 0, PP_SEL, 6, 6, 77);
    pp_emit_i(&p, 0, PP_LDI, 7, 0, 617);
    pp_emit_i(&p, 0, PP_SEL, 7, 7, 402);
    pp_emit_i(&p, 0, PP_SHL, 6, 6, 8);
    pp_emit_i(&p, 0, PP_SHL, 7, 7, 8);
    pp_emit_r(&p, 0, PP_MAX, 6, 3, 6);
    pp_emit_r(&p, 0, PP_MIN, 6, 6, 7);
    /* If clipped, reflect and damp by 3/4 with truncation toward zero. */
    pp_emit_r(&p, 0, PP_SUB, 7, 0, 5);
    pp_emit_r(&p, 0, PP_MAX, 7, 5, 7);
    pp_emit_i(&p, 0, PP_MUL16, 7, 7, 3);
    pp_emit_i(&p, 0, PP_SHR, 7, 7, 2);
    pp_emit_r(&p, 0, PP_SUB, 8, 0, 7);
    pp_emit_i(&p, 0, PP_CMPLT, 0, 5, 0);
    pp_emit_r(&p, 0, PP_SEL, 7, 7, 8);
    pp_emit_r(&p, 0, PP_CMPEQ, 0, 3, 6);
    pp_emit_r(&p, 0, PP_SEL, 5, 5, 7);
    pp_emit_i(&p, 0, PP_SHL, 5, 5, 18);
    pp_emit_r(&p, 0, PP_OR, 6, 6, 5);
    pp_result(&p, 6);
    TRY(pp_end(&p));
    return core_program(ctx, CORE_PP_V1, p.words, p.pairs, code);
}
