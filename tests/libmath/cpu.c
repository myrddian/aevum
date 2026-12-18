/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <cons32_math.h>
#include <string.h>

#define CHECK(test)                                                                                \
    do {                                                                                           \
        if (!(test)) {                                                                             \
            return __LINE__;                                                                       \
        }                                                                                          \
    } while (0)

static MathTable a, b;
static MathVector normals[256];

static int32_t ramp(uint32_t index, void *context)
{
    int32_t bias = *(int32_t *)context;
    return (int32_t)index * 2 - bias;
}

static int standard(void)
{
    CHECK(sizeof(MathTable) == 256);
    for (uint32_t kind = 0; kind < MATH_COUNT; kind++) {
        CHECK(math_generate(&a, kind) == 0);
    }
    CHECK(math_generate(&a, MATH_SIN) == 0);
    CHECK(math_generate(&b, MATH_COS) == 0);
    CHECK(math_sin127(&a, 64) == 127 && math_sin127(&a, -64) == -127);
    for (uint32_t i = 0; i < 256; i++) {
        CHECK(math_cos127(&a, i + 256) == (int32_t)math_lookup(&b, i) - 128);
    }
    CHECK(math_generate(&a, MATH_TAN) == 0);
    CHECK(math_tan512(&a, 32) == 512 && math_tan512(&a, 224) == -512);
    CHECK(math_tan512(&a, 64) == MATH_TAN_POLE && math_tan512(&a, 192) == MATH_TAN_POLE);
    CHECK(math_generate(&a, MATH_LENGTH) == 0);
    CHECK(math_lookup(&a, math_pack4(-3, 4)) == 80);
    CHECK(math_generate(&a, MATH_ATAN2) == 0);
    CHECK(math_lookup(&a, math_pack4(0, -5)) == 192);
    CHECK(math_generate(&a, MATH_I4_PRODUCT) == 0);
    for (int x = -8; x < 8; x++) {
        for (int y = -8; y < 8; y++) {
            CHECK(math_lookup(&a, math_pack4(x, y)) == x * y + MATH_I4_BIAS);
        }
    }
    return 0;
}

static int custom(void)
{
    int32_t bias = 64;
    CHECK(math_build(&a, ramp, &bias) == 0);
    CHECK(math_lookup(&a, 0) == 0 && math_lookup(&a, 100) == 136 && math_lookup(&a, 255) == 255);
    CHECK(math_load(&b, a.bytes, sizeof(a)) == 0);
    CHECK(math_load(&b, a.bytes, 255) == CONS32_DEVICE_INVALID);
    CHECK(math_load(&b, a.bytes, 257) == CONS32_DEVICE_INVALID);
    CHECK(math_generate(&b, MATH_COUNT) == CONS32_DEVICE_INVALID);
    CHECK(math_build(&b, NULL, NULL) == CONS32_DEVICE_INVALID);
    CHECK(math_compose(&b, &a, NULL) == CONS32_DEVICE_INVALID);
    CHECK(math_blend4(&b, 256) == CONS32_DEVICE_INVALID);
    CHECK(memcmp(a.bytes, b.bytes, 256) == 0);
    for (uint32_t i = 0; i < 256; i++) {
        b.bytes[i] = (uint8_t)(255u - i);
    }
    CHECK(math_compose(&b, &a, &b) == 0);
    for (uint32_t i = 0; i < 256; i++) {
        CHECK(b.bytes[i] == 255 - a.bytes[i]);
    }
    CHECK(math_compose(&a, &a, &a) == 0);
    CHECK(a.bytes[0] == 0 && a.bytes[65] == 68 && a.bytes[255] == 255);
    return 0;
}

static int scaling(void)
{
    CHECK(math_q15_mac(0, -32768, -32768) == 32767);
    CHECK(math_q15_mac(-32768, -32768, 32767) == -32768);
    CHECK(math_q15_mac(32767, 32767, 32767) == 32767);
    CHECK(math_q15_mac(0, 1, 16384) == 1);
    CHECK(math_q15_mac(0, -1, 16384) == -1);
    CHECK(math_q15_mac(-1, 1, 16384) == -1);
    CHECK(math_quantize(-100, 0, 255) == 0);
    CHECK(math_quantize(999, 0, 255) == 255);
    CHECK(math_quantize(0, -1, 1) == 128);
    CHECK(math_quantize(17, 12, 12) == 0);
    CHECK(math_quantize(-1, INT32_MIN, INT32_MAX) == 127);
    CHECK(math_quantize(0, INT32_MIN, INT32_MAX) == 128);
    CHECK(math_quantize(INT32_MAX - 1, INT32_MIN, INT32_MAX) == 255);
    CHECK(math_blend4(&a, 0) == 0 && math_lookup(&a, 0x34) == 4);
    CHECK(math_blend4(&a, 255) == 0 && math_lookup(&a, 0x34) == 3);
    CHECK(math_blend4(&a, 128) == 0 && math_lookup(&a, 0xf0) == 8);
    MathVector light = {0, 0, 127};
    normals[0].z = -127;
    normals[1].z = 127;
    normals[2].z = 64;
    CHECK(math_diffuse(&a, normals, &light) == 0);
    CHECK(a.bytes[0] == 0 && a.bytes[1] == 255 && a.bytes[2] == 129);
    return 0;
}

int main(void)
{
    int error = standard();
    if (!error) {
        error = custom();
    }
    if (!error) {
        error = scaling();
    }
    Print("LIBMATH CPU %d\n", error);
    return error;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
