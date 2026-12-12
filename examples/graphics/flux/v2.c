/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "flux.h"

#include <cons32_g2.h>
#include <cons32_gfx2.h>

#define SIZE(w, h) CONS32_PACK_XY(w, h)
#define INPUT 0x80000013u
#define TEXTURE 0x80000112u /* wrapping 4 bpp in input TRAM */
#define BACK 0x80001003u
#define WAIT_MS 2000u

static uint32_t staging[FLUX_TUNNEL_BYTES / 4];
static bool polar;

/* One LOAD from the asset's VRAM allocation. View the packed texture and
 * optional angle/depth fields as a single rectangle of bytes for the move. */
static Cons32DeviceStatus load(uint32_t bytes)
{
    uint32_t asset, done, fence;
    Cons32G2Asset info;
    uint32_t shape = SIZE(512, bytes / 512);
    uint32_t source[16] = {0, shape, 512, 0x80000003};
    uint32_t target[16] = {0, shape, 512, INPUT};
    uint32_t transfer[16] = {3, 4, 0, 0, 0, 0, shape};
    static const uint32_t list[] = {0x30000020, 0};

    TRY(g2_asset_alloc(bytes, 0, &asset));
    TRY(g2_asset_upload(asset, 0, (const uint8_t *)staging, bytes, &done));
    if (done != bytes) {
        return CONS32_DEVICE_IO;
    }
    TRY(g2_asset_info(asset, &info));
    source[0] = info.vram;
    TRY(g2_raw_begin());
    TRY(g2_raw_slot(3, source));
    TRY(g2_raw_slot(4, target));
    TRY(g2_raw_slot(32, transfer));
    TRY(g2_raw_words(0, list, 2));
    TRY(g2_raw_commit(0, &fence));
    return g2_frame_wait(fence, CONS32_G2_PUBLISHED, WAIT_MS);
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
    static const uint32_t angle[16] = {FLUX_TEXTURE, SIZE(640, 352), 640, INPUT};
    static const uint32_t depth[16] = {FLUX_TEXTURE + FLUX_FIELD, SIZE(640, 352), 640, INPUT};
    static const uint32_t view[16] = {64 * 640, SIZE(640, 352), 640, BACK};
    static const uint32_t program[16] = {
        0x10100000, 0x51080000, /* TEX.LIN R0,S1 | LDU R2,U0 */
        0x12200000, 0x04020000, /* TEX.LIN R1,S2 | ADD R0,R0,R2 */
        0,          0x1E980004, /* SHR R5,R1,4 */
        0,          0x51880001, /* LDU R3,U1 */
        0,          0x04930000, /* ADD R1,R1,R3 */
        0x19000800, 0x46450000, /* TEX.REG R4,S0,R0,R1 | BANK R4,R4,R5 */
        0,          0x5C400000, /* OUT R4 */
    };
    static const uint32_t list[] = {
        0x10000300, 0x10000401, 0x10000502,     /* SURF S0..S2 */
        0x11000620,                             /* PROG 32,7 */
        0x13010021, 0x100,                      /* UNIL U0..U1 */
        0x22010006, 48,                         /* BANDS viewport */
        0x20020000, 0,          SIZE(640, 352), /* DRAW */
        0x23000000, 0,                          /* ENDB, END */
    };
    TRY(g2_raw_slot(4, angle));
    TRY(g2_raw_slot(5, depth));
    TRY(g2_raw_slot(6, view));
    TRY(g2_raw_slot(32, program));
    return g2_raw_words(0, list, sizeof(list) / 4);
}

Cons32DeviceStatus flux_open(bool tunnel)
{
    static const uint32_t texture[16] = {0, SIZE(256, 256), 128, TEXTURE};
    uint32_t bytes = tunnel ? FLUX_TUNNEL_BYTES : FLUX_TEXTURE;
    Cons32G2Caps caps;
    polar = tunnel;
    if (FileReadAt(FLUX_ART, (uint8_t *)staging, bytes,
                   sizeof(flux_tables) + (tunnel ? FLUX_TEXTURE : 0)) < 0) {
        return CONS32_DEVICE_IO;
    }
    TRY(g2_open(CONS32_G2_640, 0));
    TRY(g2_caps(&caps));
    if (caps.tram_input < bytes) {
        return CONS32_DEVICE_NO_SPACE;
    }
    TRY(g2_palette_set(CONS32_G2_PALETTE_RASTER, 0, flux_tables.palette, 256));
    TRY(load(bytes));
    TRY(g2_raw_slot(3, texture));
    return tunnel ? tunnel_list() : affine_list();
}

Cons32DeviceStatus flux_submit(uint32_t n, uint32_t *fence)
{
    int32_t uniforms[16] = {0};
    if (polar) {
        uniforms[0] = flux_tables.sine[(2u * n) & 1023u] / 1024;
        uniforms[1] = (int32_t)((2u * n) & 255u);
    } else {
        flux_matrix(n, uniforms);
    }
    TRY(g2_raw_slot(33, (const uint32_t *)uniforms));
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
