/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "components.h"

DatapathResult cons32_alu(enum alu_operation operation, uint32_t l, uint32_t m, uint32_t position,
                          uint32_t width)
{
    uint32_t value = 0;
    uint32_t flags = 0;
    uint32_t shift = m & 31u;

    switch (operation) {
    case ALU_PASS_L: value = l; break;
    case ALU_PASS_M: value = m; break;
    case ALU_ADD:
        value = l + m;
        if (value < l) {
            flags |= CONS32_CARRY;
        }
        break;
    case ALU_SUB:
        value = l - m;
        if (l >= m) {
            flags |= CONS32_CARRY;
        }
        break;
    case ALU_AND: value = l & m; break;
    case ALU_OR: value = l | m; break;
    case ALU_XOR: value = l ^ m; break;
    case ALU_NOT: value = ~l; break;
    case ALU_SHL: value = l << shift; break;
    case ALU_SHR: value = l >> shift; break;
    case ALU_SAR:
        value = l >> shift;
        if (l >> 31) {
            value |= ~(UINT32_MAX >> shift);
        }
        break;
    case ALU_MUL: value = l * m; break;
    case ALU_MULH:
    case ALU_MULQ16: {
        /* Convert the operands without implementation-defined signed narrowing.
         * The signed product fits in int64_t even for INT32_MIN squared. */
        int64_t a = (int64_t)(l ^ UINT32_C(0x80000000)) - INT64_C(0x80000000);
        int64_t b = (int64_t)(m ^ UINT32_C(0x80000000)) - INT64_C(0x80000000);
        value = (uint32_t)((uint64_t)(a * b) >> (operation == ALU_MULH ? 32 : 16));
        break;
    }
    case ALU_EXTRACT: value = (m >> position) & (UINT32_MAX >> (32 - width)); break;
    case ALU_DEPOSIT: {
        uint32_t mask = UINT32_MAX >> (32 - width);
        value = (l & ~(mask << position)) | ((m & mask) << position);
        break;
    }
    }

    if (value == 0) {

        flags |= CONS32_ZERO;

    }
    if (value >> 31) {
        flags |= CONS32_NEGATIVE;
    }
    return (DatapathResult){value, flags};
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
