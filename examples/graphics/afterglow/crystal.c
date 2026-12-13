/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "glow.h"

typedef struct {
    int32_t x, y;
} Point;

static Point project(int32_t x, int32_t y, int32_t z, uint32_t t)
{
    int32_t c = wave(2 * t + 256), s = wave(2 * t);
    int32_t q = (y * c - z * s) / 1024;
    z = (y * s + z * c) / 1024;
    c = wave(t + 256);
    s = wave(t);
    int32_t focal = 415 + (30 - (int32_t)(t % 30)) * 2;
    int32_t divisor = 384 - z;
    Point p = {320 + (x * c - q * s) * focal / (1024 * divisor),
               240 + (x * s + q * c) * focal / (1024 * divisor)};
    return p;
}

static int32_t minimum(int32_t a, int32_t b)
{
    return a < b ? a : b;
}

static int32_t maximum(int32_t a, int32_t b)
{
    return a > b ? a : b;
}

/* Invert the two projected edge vectors to take the screen triangle
 * back to the triangular decal. Outside it the sampler returns zero. */
static Cons32DeviceStatus face(CoreBinding shader, Point a, Point b, Point c, uint32_t tint)
{
    int32_t bx = b.x - a.x, by = b.y - a.y, cx = c.x - a.x, cy = c.y - a.y;
    int32_t det = bx * cy - by * cx;
    if (det < 128) {
        return CONS32_DEVICE_OK;
    }
    int32_t scale = (64 * 65536) / det;
    int32_t u = cy * scale, v = -cx * scale, w = -by * scale, h = bx * scale;
    TRY(uniform(shader, 0, 192 + 16 * tint));
    TRY(uniform(shader, 18, u));
    TRY(uniform(shader, 19, v));
    TRY(uniform(shader, 20, w));
    TRY(uniform(shader, 21, h));
    TRY(uniform(shader, 22, 0u - (uint32_t)u * a.x - (uint32_t)v * a.y));
    TRY(uniform(shader, 23, 0u - (uint32_t)w * a.x - (uint32_t)h * a.y));
    int32_t x = minimum(a.x, minimum(b.x, c.x));
    int32_t y = minimum(a.y, minimum(b.y, c.y));
    CoreRect area = {x, y, maximum(a.x, maximum(b.x, c.x)) - x,
                     maximum(a.y, maximum(b.y, c.y)) - y};
    return paint(shader, area);
}

/* A convex hexagonal bipyramid needs only back-face removal. */
Cons32DeviceStatus crystal(uint32_t t, CoreBinding shader)
{
    Point ring[6];
    Point north = project(0, -125, 0, t);
    Point south = project(0, 125, 0, t);
    for (uint32_t i = 0; i < 6; i++) {
        uint32_t a = 3 * t + 1024 * i / 6;
        ring[i] = project(wave(a + 256) / 10, 0, wave(a) / 10, t);
    }
    for (uint32_t i = 0; i < 6; i++) {
        Point p = ring[i], q = ring[(i + 1) % 6];
        TRY(face(shader, north, p, q, i % 4));
        TRY(face(shader, south, q, p, (i + 2) % 4));
    }
    return CONS32_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
