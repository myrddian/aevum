// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "components.h"

// Use the machine ALU for the existing encodings, including every flag.
// Wider signed temporaries avoid undefined overflow at INT_MIN / -1.
static int64_t as_signed(uint32_t word)
{
    return (int64_t)(word ^ UINT32_C(0x80000000)) - INT64_C(0x80000000);
}

uint64_t split_reference(unsigned op, uint32_t x, uint32_t y, uint32_t imm)
{
    if (op < 16) {
        unsigned width = ((imm >> 5) & 31) + 1;
        DatapathResult v = cons32_alu((enum alu_operation)op, x, op == 1 ? imm : y, imm & 31, width);
        return ((uint64_t)v.flags << 32) | v.value;
    }
    int64_t a = as_signed(x);
    int64_t b = as_signed(y);
    uint32_t value = 0;
    if (op <= 19 && y == 0) return UINT64_C(9) << 36;
    switch (op) {
    case 16: value = (uint32_t)(a / b); break;
    case 17: value = (uint32_t)(a % b); break;
    case 18: value = x / y; break;
    case 19: value = x % y; break;
    case 20: value = x == y; break;
    case 21: value = x < y; break;
    case 22: value = a < b; break;
    case 23: value = a > b; break;
    case 24: value = a <= b; break;
    }
    uint32_t flags = value == 0 ? CONS32_ZERO : (value >> 31) ? CONS32_NEGATIVE : 0;
    return ((uint64_t)flags << 32) | value;
}
