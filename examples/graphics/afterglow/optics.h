// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AFTERGLOW_OPTICS_H
#define AFTERGLOW_OPTICS_H

#include "glow.h"
#include <stdbool.h>

/* Two optical maps address a third texture. U0 and U1 move the material
 * independently of the transform used to read the coordinate fields. */
static void optical_program(PPProgram *p, uint32_t base, bool dissolve)
{
    pp_begin(p);
    pp_emit(p, pp_tex_aff(0, 0), pp_alu_i(PP_LDU, 2, 0, 0));
    pp_emit(p, pp_tex_aff(1, 1), pp_alu_i(PP_LDU, 3, 0, 1));
    pp_emit(p, pp_tex_aff(4, 3), pp_alu_r(PP_ADD, 0, 0, 2));
    pp_emit(p, pp_nop(), pp_alu_r(PP_ADD, 1, 1, 3));
    if (base == GLASS_U) {
        pp_emit(p, pp_tex_reg(5, 2, 0, 1), pp_alu_i(PP_CMPGE, 0, 4, 2));
        pp_emit(p, pp_nop(), pp_alu_r(PP_SEL, 5, 4, 5));
        pp_emit(p, pp_nop(), pp_key(4, 0));
    } else {
        pp_emit(p, pp_tex_reg(5, 2, 0, 1), pp_key(4, 0));
        /* WAVES is strictly positive. At zero threshold KEY already has
         * the final predicate, so the fifth texture read is redundant. */
        if (dissolve) {
            pp_emit(p, pp_tex_lin(6, 4), pp_alu_r(PP_SEL, 6, 6, 7));
            pp_emit(p, pp_nop(), pp_alu_i(PP_LDU, 7, 0, 2));
            pp_emit(p, pp_nop(), pp_alu_r(PP_CMPLT, 0, 7, 6));
        }
    }
    pp_emit(p, pp_nop(), pp_out(5));
}

#endif
