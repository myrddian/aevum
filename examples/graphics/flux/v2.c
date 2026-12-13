/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "flux.h"

#include <cons32_g2.h>
#include <cons32_gfx2.h>

#define SIZE(w, h) CONS32_PACK_XY(w, h)
#define BACK 0x80001003u
#define WAIT_MS 2000u

static uint32_t staging[FLUX_TUNNEL_BYTES / 4];
static bool polar;

static uint32_t asset;

#define ANGLE_ADD 0x04080000u /* ADD R0,R0,imm */
#define DEPTH_ADD 0x04980000u /* ADD R1,R1,imm */

/* The texture and fields can exceed physical input TRAM. */
static Cons32DeviceStatus load(uint32_t bytes)
{
    uint32_t done;
    TRY(g2_asset_alloc(bytes, 0, &asset));
    TRY(g2_asset_upload(asset, 0, (const uint8_t *)staging, bytes, &done));
    if (done != bytes) {
        return CONS32_DEVICE_IO;
    }
    TRY(g2_raw_begin());
    return g2_raw_managed(3, asset, 0, 256, 256, 128, CONS32_G2_INPUT4 | CONS32_G2_WRAP);
}

/* S0 holds the texture. UNIL reads the six matrix words from slot 33.
 * Every pixel in the band gets a colour, including index zero. */
static Cons32DeviceStatus affine_list(void)
{
    static const uint32_t sample[16] = {0x10800000, 0x5C000000}; /* TEX.AFF R0,S0 | OUT R0 */
    static const uint32_t list[] = {
        0x10000300, 0x11000020,                 /* SURF S0,3 and PROG 32,1 */
        0x13010021, 0x512,                      /* UNIL U18..U23 */
        0x22010001, 48,                         /* BANDS raster back */
        0x20020000, 0,          SIZE(640, 480), /* DRAW */
        0x23000000, 0,                          /* ENDB, END */
    };
    TRY(g2_raw_slot(32, sample));
    return g2_raw_words(0, list, sizeof(list) / 4);
}

/* The angle and depth at this output pixel become the coordinates for
 * a third fetch. Select the fog bank from depth before adding travel.
 * Slot 6 draws between two 64-line borders on the cleared raster pages. */
static Cons32DeviceStatus tunnel_list(void)
{
    static const uint32_t view[16] = {64 * 640, SIZE(640, 352), 640, BACK};
    static const uint32_t program[16] = {
        0x12200000, 0x1E980004, /* TEX.LIN R1,S2 | SHR R5,R1,4 */
        0x10100000, ANGLE_ADD,  /* TEX.LIN R0,S1 | scroll angle */
        0,          DEPTH_ADD,  /* advance depth */
        0x19000800, 0x46450000, /* TEX.REG R4,S0,R0,R1 | BANK R4,R4,R5 */
        0,          0x5C400000, /* OUT R4 */
    };
    static const uint32_t list[] = {
        0x10000300, 0x10000401, 0x10000502,     /* SURF S0..S2 */
        0x11000420,                             /* PROG 32,5 */
        0x22010006, 48,                         /* BANDS viewport */
        0x20020000, 0,          SIZE(640, 352), /* DRAW */
        0x23000000, 0,                          /* ENDB, END */
    };
    TRY(g2_raw_managed(4, asset, FLUX_TEXTURE, 640, 352, 640, CONS32_G2_INPUT8));
    TRY(g2_raw_managed(5, asset, FLUX_TEXTURE + FLUX_FIELD, 640, 352, 640, CONS32_G2_INPUT8));
    TRY(g2_raw_slot(6, view));
    TRY(g2_raw_slot(32, program));
    return g2_raw_words(0, list, sizeof(list) / 4);
}

/* The previous program can leave pixels in both pages. The tunnel only
 * covers the centre, so clear both pages once before entering raw mode. */
static Cons32DeviceStatus clear_pages(void)
{
    Cons32G2Cmd clear = {0};
    Cons32G2List list;
    uint32_t fence;
    clear.op = CONS32_G2_OP_FILL;
    clear.w = 640;
    clear.h = 480;
    TRY(g2_list_init(&list));
    list.first = &clear;
    for (int i = 0; i < 2; i++) {
        TRY(g2_submit(&list, CONS32_G2_FLIP, &fence));
        TRY(g2_frame_wait(fence, CONS32_G2_PUBLISHED, WAIT_MS));
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus flux_open(bool tunnel)
{
    uint32_t bytes = tunnel ? FLUX_TUNNEL_BYTES : FLUX_TEXTURE;
    polar = tunnel;
    if (FileReadAt(FLUX_ART, (uint8_t *)staging, bytes,
                   sizeof(flux_tables) + (tunnel ? FLUX_TEXTURE : 0)) < 0) {
        return CONS32_DEVICE_IO;
    }
    TRY(g2_open(CONS32_G2_640, 0));
    TRY(g2_palette_set(CONS32_G2_PALETTE_RASTER, 0, flux_tables.palette, 256));
    if (tunnel) {
        TRY(clear_pages());
    }
    TRY(load(bytes));
    return tunnel ? tunnel_list() : affine_list();
}

Cons32DeviceStatus flux_submit(uint32_t n, uint32_t *fence)
{
    if (polar) {
        /* Patching the two immediates once replaces two uniform loads per
         * group. The texture wraps on both axes, including negative angles. */
        uint32_t angle = (uint32_t)(flux_tables.sine[(2u * n) & 1023u] / 1024);
        Cons32G2Patch scroll[2] = {
            {32, 3, ANGLE_ADD | (angle & 255u)},
            {32, 5, DEPTH_ADD | ((2u * n) & 255u)}
        };
        TRY(g2_raw_patch(scroll, 2));
    } else {
        int32_t uniforms[16] = {0};
        flux_matrix(n, uniforms);
        TRY(g2_raw_slot(33, (const uint32_t *)uniforms));
    }
    return g2_raw_commit(CONS32_G2_RAW_FLIP_RASTER, fence);
}

/* At STARTED the working bank is free. Fill it while the device draws. */
Cons32DeviceStatus flux_wait(uint32_t fence, bool drain)
{
    return g2_frame_wait(fence, drain ? CONS32_G2_PUBLISHED : CONS32_G2_STARTED, WAIT_MS);
}

uint32_t flux_cost(void)
{
    return *CONS32_GFX2_FRAME_COST;
}

void flux_close(void)
{
    g2_close();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
