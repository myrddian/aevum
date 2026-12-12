/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef SCENE_BENCH_H
#define SCENE_BENCH_H

#include <cons32.h>
#include <cons32_scene.h>
#include <kernel.h>
#include <string.h>

#define BALLS 16u
#define XY(x, y) (((uint32_t)(x) & 65535u) | ((uint32_t)(y) << 16))
#define REQUIRE(expr)                                                                              \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            Print("scene check %s %u\n", __FILE__, __LINE__);                                      \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)
#define OK(call) REQUIRE((call) == CONS32_DEVICE_OK)

typedef struct {
    uint8_t tiles[8][32];
    uint16_t maps[2][1024];
} Art;

typedef struct {
    uint32_t width, height;
    int32_t x[BALLS], y[BALLS];
    uint32_t scroll[2];
} World;

/* Both executables use the same fixture, motion, timing and frame-cost register. */
extern Art art;
extern World world;
int32_t bench_run(uint32_t width, const char *mode);
int32_t bench_open(void);
int32_t bench_draw(uint32_t moving, uint32_t *fence);
int32_t bench_palette(const uint32_t *colors);
int32_t bench_wait(uint32_t fence, bool publish);
int32_t bench_close(void);

int32_t raw_open(const Art *art, const World *world);
int32_t raw_draw(const World *world, uint32_t moving, bool emit, uint32_t *fence);
int32_t scene_checks(const char *test);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
