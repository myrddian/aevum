/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include <cons32_math.h>

/* Index with the foreground nibble above the background nibble. */
Cons32DeviceStatus math_blend4(MathTable *out, uint32_t alpha)
{
    if (!out || alpha > 255) {
        return CONS32_DEVICE_INVALID;
    }
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t fg = i >> 4;
        uint32_t bg = i & 15u;
        out->bytes[i] = (uint8_t)((fg * alpha + bg * (255u - alpha) + 127u) / 255u);
    }
    return CONS32_DEVICE_OK;
}

/* Unit vectors have length 127. Supply 256 normals in texture index order. */
Cons32DeviceStatus math_diffuse(MathTable *out, const MathVector *normals, const MathVector *light)
{
    if (!out || !normals || !light) {
        return CONS32_DEVICE_INVALID;
    }
    for (uint32_t i = 0; i < 256; i++) {
        const MathVector *n = &normals[i];
        int32_t dot = n->x * light->x + n->y * light->y + n->z * light->z;
        out->bytes[i] = math_quantize(dot, 0, 127 * 127);
    }
    return CONS32_DEVICE_OK;
}

int16_t math_q15_mac(int16_t acc, int16_t a, int16_t b)
{
    /* The exact sum fits signed 32 bits, including the negative extreme.
     * Round in unsigned magnitude so adding the half unit is also safe. */
    int32_t sum = (int32_t)acc * 32768 + (int32_t)a * (int32_t)b;
    uint32_t magnitude = sum < 0 ? 0u - (uint32_t)sum : (uint32_t)sum;
    int32_t value = (int32_t)((magnitude + 16384u) >> 15);
    if (sum < 0) {
        return value >= 32768 ? -32768 : -value;
    }
    return value > 32767 ? 32767 : value;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
