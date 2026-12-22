/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef FLUX_H
#define FLUX_H

#include <aevum.h>
#include <aevum_device.h>
#include <kernel.h>

#define FLUX_ART "/DEMO/FLUX.DAT"
#define FLUX_TEXTURE 32768u
#define FLUX_FIELD (640u * 352u)
#define FLUX_TUNNEL_BYTES (FLUX_TEXTURE + 2u * FLUX_FIELD)
#define FLUX_FRAMES 120u
#define FLUX_TURN 512u

typedef struct {
    uint32_t palette[256];
    int32_t sine[1024];
} FluxTables;

extern FluxTables flux_tables;

void flux_matrix(uint32_t n, int32_t *m);
AevumDeviceStatus flux_start(bool tunnel);
AevumDeviceStatus flux_open(bool tunnel);
AevumDeviceStatus flux_submit(uint32_t n, uint32_t *fence);
AevumDeviceStatus flux_wait(uint32_t fence, bool drain);
uint32_t flux_cost(void);
void flux_close(void);

#define TRY(call)                                                                                  \
    do {                                                                                           \
        AevumDeviceStatus result = (call);                                                        \
        if (result != AEVUM_DEVICE_OK) {                                                          \
            return result;                                                                         \
        }                                                                                          \
    } while (0)

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
