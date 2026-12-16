/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include <cons32_math.h>
#include <string.h>

#include "math_tables.h"

Cons32DeviceStatus math_load(MathTable *out, const uint8_t *bytes, uint32_t count)
{
    if (!out || !bytes || count != sizeof(out->bytes)) {
        return CONS32_DEVICE_INVALID;
    }
    memmove(out->bytes, bytes, count);
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus math_generate(MathTable *out, uint32_t kind)
{
    if (kind >= MATH_COUNT) {
        return CONS32_DEVICE_INVALID;
    }
    return math_load(out, math_tables + kind * 256u, 256);
}

Cons32DeviceStatus math_build(MathTable *out, MathSample sample, void *context)
{
    if (!out || !sample) {
        return CONS32_DEVICE_INVALID;
    }
    MathTable result;
    for (uint32_t i = 0; i < 256; i++) {
        int32_t value = sample(i, context);
        result.bytes[i] = value < 0 ? 0 : value > 255 ? 255 : (uint8_t)value;
    }
    return math_load(out, result.bytes, 256);
}

Cons32DeviceStatus math_compose(MathTable *out, const MathTable *first, const MathTable *second)
{
    if (!out || !first || !second) {
        return CONS32_DEVICE_INVALID;
    }
    MathTable result;
    for (uint32_t i = 0; i < 256; i++) {
        result.bytes[i] = second->bytes[first->bytes[i]];
    }
    return math_load(out, result.bytes, 256);
}

/* Round 255 * offset / span to nearest, ties up. For wide spans, build
 * the numerator modulo span one bit at a time, without a 64-bit product. */
uint8_t math_quantize(int32_t value, int32_t low, int32_t high)
{
    if (low >= high || value <= low) {
        return 0;
    }
    if (value >= high) {
        return 255;
    }
    uint32_t span = (uint32_t)high - (uint32_t)low;
    uint32_t offset = (uint32_t)value - (uint32_t)low;
    if (span <= 0x00ffffffu) {
        return (uint8_t)((offset * 255u + span / 2u) / span);
    }
    uint32_t quotient = 0;
    uint32_t remainder = 0;
    for (uint32_t bit = 0; bit < 8; bit++) {
        quotient *= 2;
        if (remainder >= span - remainder) {
            remainder -= span - remainder;
            quotient++;
        } else {
            remainder += remainder;
        }
        if (remainder >= span - offset) {
            remainder -= span - offset;
            quotient++;
        } else {
            remainder += offset;
        }
    }
    return (uint8_t)(quotient + (remainder >= span - remainder));
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
