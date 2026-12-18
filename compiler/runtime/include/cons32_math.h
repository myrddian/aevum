/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef CONS32_MATH_H
#define CONS32_MATH_H

#include <cons32_device.h>

/* LIBMATH v1. Encoding and rounding are defined in spec/abi/libmath-v1.md. */
typedef struct {
    uint8_t bytes[256];
} MathTable;

typedef struct {
    int8_t x, y, z;
} MathVector;

typedef int32_t (*MathSample)(uint32_t index, void *context);

#define MATH_SIN 0u
#define MATH_COS 1u
#define MATH_TAN 2u
#define MATH_ATAN2 3u
#define MATH_LENGTH 4u
#define MATH_I4_PRODUCT 5u
#define MATH_RECIPROCAL 6u
#define MATH_RSQRT 7u
#define MATH_SQRT 8u
#define MATH_LOG2 9u
#define MATH_EXP2 10u
#define MATH_POW 11u
#define MATH_SQUARE 12u
#define MATH_SMOOTHSTEP 13u
#define MATH_GAMMA22 14u
#define MATH_SIGMOID 15u
#define MATH_TANH 16u
#define MATH_GELU 17u
#define MATH_FOG 18u
#define MATH_PAN 19u
#define MATH_COUNT 20u

#define MATH_TAN_POLE (-32768)
#define MATH_I4_BIAS 56

/* Signed Q1.15. Round to nearest, ties away from zero, then saturate. */
int16_t math_q15_mac(int16_t acc, int16_t a, int16_t b);

Cons32DeviceStatus math_generate(MathTable *out, uint32_t kind);
Cons32DeviceStatus math_load(MathTable *out, const uint8_t *bytes, uint32_t count);
Cons32DeviceStatus math_build(MathTable *out, MathSample sample, void *context);
Cons32DeviceStatus math_compose(MathTable *out, const MathTable *first, const MathTable *second);
Cons32DeviceStatus math_blend4(MathTable *out, uint32_t alpha);
Cons32DeviceStatus math_diffuse(MathTable *out, const MathVector *normals, const MathVector *light);
uint8_t math_quantize(int32_t value, int32_t low, int32_t high);

/* Match REMAP's wrap and zero extension. Each argument is evaluated once. */
#define math_lookup(table, index) ((table)->bytes[(uint32_t)(index) & 255u])
#define math_pack4(x, y) ((((uint32_t)(x) & 15u) << 4) | ((uint32_t)(y) & 15u))

/* Both helpers take the same MATH_SIN table. One turn is 256 steps. */
#define math_sin127(sine, angle) ((int32_t)math_lookup(sine, angle) - 128)
#define math_cos127(sine, angle) math_sin127(sine, (uint32_t)(angle) + 64u)

static inline int32_t math_tan512(const MathTable *tangent, uint32_t angle)
{
    uint32_t i = angle & 127u;
    return (int32_t)tangent->bytes[i] + 256 * (int32_t)tangent->bytes[i + 128] - 32768;
}

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
