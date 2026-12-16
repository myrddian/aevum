/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef CONS32_MATH_PP_H
#define CONS32_MATH_PP_H

#include <cons32_gfxcore.h>
#include <cons32_math.h>
#include <cons32_pp.h>

/* CORE takes a copy. Call before recording a draw with this binding. */
static inline Cons32DeviceStatus math_bind(CoreContext ctx, CoreBinding binding, uint32_t slot,
                                           const MathTable *table)
{
    if (!table) {
        return CONS32_DEVICE_INVALID;
    }
    return core_bind_remap(ctx, binding, slot, table->bytes);
}

/* Return the ALU word so the caller can still use the FETCH slot. */
#define math_remap(rd, ra, slot) pp_alu_i(PP_REMAP, (rd), (ra), (slot))

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
