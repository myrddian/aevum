/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "isa.h"

int isa_context_code_valid(int isa, int is_read, uint32_t code)
{
    if (isa != CONS32_ISA_V7) {
        return 0;
    }
    if (is_read) {
        return code <= 18;
    }
    return code <= 7 || (11 <= code && code <= 14) || code == 17;
}

const char *isa_context_code_range(int isa, int is_read)
{
    if (isa != CONS32_ISA_V7) {
        return "unavailable";
    }
    return is_read ? "0 to 18" : "0 to 7, 11 to 14 or 17";
}

/* The selectors of the optional protected CPU profile (spec/isa/native-v6.md), which only the
 * stack-v6-mmu microcode implements: ROOT to CTRL are read, ROOT, ENTER, CTRL and RESUME written. */
int isa_mmu_context_code_valid(int isa, int is_read, uint32_t code)
{
    if (isa != CONS32_ISA_V7) {
        return 0;
    }
    if (is_read) {
        return 24 <= code && code <= 29;
    }
    return code == 24 || code == 25 || code == 29 || code == 30;
}

const char *isa_mmu_context_code_range(int isa, int is_read)
{
    if (isa != CONS32_ISA_V7) {
        return "unavailable";
    }
    return is_read ? "24 to 29" : "24, 25, 29 or 30";
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
