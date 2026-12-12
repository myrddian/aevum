/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef CONS32_PP_ENCODING_H
#define CONS32_PP_ENCODING_H

#include <cons32_pp.h>
#include <stdbool.h>

/* Static PP v1 checks shared by the builder and CORE. Surface and table
 * requirements depend on bindings and belong to the draw. */
static bool pp_fetch_valid(uint32_t word)
{
    uint32_t mode = (word >> 23) & 3u;
    switch (word >> 28) {
    case 0: /* NOP */
        return word == 0;
    case 1: /* TEX may use ru and rv only in REG mode. */
        if (mode == 2) {
            return (word & 0x000e07ffu) == 0;
        }
        return mode < 2 && (word & 0x000fffffu) == 0;
    case 2: /* TILE */
        return mode < 2 && (word & 0x0001ffffu) == 0;
    case 3: /* SPR */
        return mode < 2 && (word & 0x000fffffu) == 0;
    case 4: /* DST */
        return (word & 0x01ffffffu) == 0;
    default:
        return false;
    }
}

/* The general constructors and the raw decoder use identical operand rules. */
static bool pp_operands_valid(uint32_t op, uint32_t rd, uint32_t ra, uint32_t b, bool imm)
{
    if (rd > 7 || ra > 7 || b > (imm ? 65535u : 7u)) {
        return false;
    }
    if (op >= PP_ADD && op <= PP_BANK) {
        return op < PP_CMPEQ || op > PP_KEY || rd == 0;
    }
    switch (op) {
    case PP_REMAP:
        return imm && b < 4;
    case PP_LDI:
        return imm && ra == 0;
    case PP_LDU:
        return imm && ra == 0 && b < 28;
    case PP_LDX:
    case PP_LDY:
        return !imm && ra == 0 && b == 0;
    default:
        return false;
    }
}

static bool pp_pair_valid(uint32_t fetch, uint32_t alu)
{
    if (!pp_fetch_valid(fetch)) {
        return false;
    }
    uint32_t op = alu >> 26;
    if (op == 0) {
        return alu == 0;
    }
    if (op == 0x17u) { /* OUT uses only ra. */
        return (alu & 0x038fffffu) == 0;
    }
    bool imm = (alu & 0x80000u) != 0;
    if ((alu & (imm ? 0x70000u : 0xffffu)) != 0) {
        return false;
    }
    uint32_t b = imm ? alu & 0xffffu : (alu >> 16) & 7u;
    return pp_operands_valid(op, (alu >> 23) & 7u, (alu >> 20) & 7u, b, imm);
}

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
