/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AFTERGLOW_H
#define AFTERGLOW_H

#include <aevum_gfxcore.h>
#include <aevum_pp.h>

#define TRY(call)                                                                                  \
    do {                                                                                           \
        AevumDeviceStatus result = (call);                                                        \
        if (result != AEVUM_DEVICE_OK) {                                                          \
            return result;                                                                         \
        }                                                                                          \
    } while (0)

enum {
    STARS,
    CITY,
    ANGLE,
    DEPTH,
    CIRCUIT,
    LOGO_U,
    LOGO_V,
    LETTERS,
    WAVES,
    ROAD_U,
    ROAD_V,
    FACET,
    CHROME,
    GLASS_U,
    GLASS_V,
    RIM,
    CAPTIONS,
    RIPPLES = CAPTIONS + 6,
    FIELDS = RIPPLES + 16
};

typedef struct {
    uint32_t offset, width, height;
} Field;

typedef struct {
    uint32_t palette[256];
    int32_t sine[1024];
    Field view[FIELDS];
    uint32_t sky[360], sun[360];
    uint8_t pixels[524288];
} Atlas;

extern Atlas atlas;
extern CoreContext ctx;
extern CoreView view[FIELDS];
extern CoreFrame frame;

AevumDeviceStatus stream_start(const uint32_t *data, uint32_t bytes, uint32_t offset);
AevumDeviceStatus stream_position(uint32_t *position);
int32_t wave(uint32_t angle);
AevumDeviceStatus effects(void);
AevumDeviceStatus scene(uint32_t section, uint32_t t, uint32_t remaining);
AevumDeviceStatus crystal(uint32_t t, CoreBinding shader);
AevumDeviceStatus uniform(CoreBinding b, uint32_t i, uint32_t value);
AevumDeviceStatus paint(CoreBinding b, CoreRect area);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
