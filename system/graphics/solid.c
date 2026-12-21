/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "solid.h"
#include "mesh.h"
#include "v2/copblit_v2.h"

#include <cons32.h>
#include <cons32_pp.h>
#include <kernel.h>
#include <string.h>

/* The mesh fits between the title and the fixed shadow at y=424. At most
 * one of each opposite pair of faces is visible. Each row needs just two
 * words per visible face instead of one transfer descriptor per span. */
#define LEFT 192
#define TOP 184
#define WIDTH 256
#define HEIGHT 240
#define PLANES (DEMO_FACES / 2u)
/* The glyphs and their shadows occupy source rows 19..41. Leave the
 * fixed stars above and below the sign untouched in both raster pages. */
#define TITLE_TOP 16
#define TITLE_ROWS 56
#define TITLE_WIDTH (2 * LOGO_WIDTH)
#define BACK 0x80001003u
#define XY(x, y) CONS32_PACK_XY(x, y)
#define TRY(call) do { Cons32DeviceStatus s = (call); if (s) { return s; } } while (0)

typedef struct {
    uint32_t bounds[PLANES][HEIGHT * 2];
    uint32_t scroll[TITLE_ROWS];
} Rows;

static Rows rows;
static uint32_t tables[2];
static uint32_t logo;

/* Left is exclusive after subtracting one. Its low byte carries the colour.
 * Both differences must be negative, so an empty (0,0) span writes nothing. */
static Cons32DeviceStatus programs(void)
{
    PPProgram p = {0};
    pp_begin(&p);
    pp_emit(&p, pp_nop(), pp_alu_r(PP_LDX, 0, 0, 0));
    pp_emit(&p, pp_nop(), pp_alu_i(PP_LDU, 1, 0, 0));
    pp_emit(&p, pp_nop(), pp_alu_i(PP_LDU, 2, 0, 1));
    pp_emit(&p, pp_nop(), pp_alu_r(PP_SUB, 3, 0, 2));
    pp_emit(&p, pp_nop(), pp_alu_i(PP_SAR, 4, 1, 8));
    pp_emit(&p, pp_nop(), pp_alu_r(PP_SUB, 4, 4, 0));
    pp_emit(&p, pp_nop(), pp_alu_r(PP_AND, 3, 3, 4));
    pp_emit(&p, pp_nop(), pp_alu_i(PP_CMPLT, 0, 3, 0));
    pp_emit(&p, pp_nop(), pp_out(1));
    TRY(pp_end(&p));
    TRY(g2_raw_slot(32, p.words));
    TRY(g2_raw_slot(33, p.words + 16));

    pp_begin(&p);
    pp_emit(&p, pp_nop(), pp_alu_i(PP_LDI, 0, 0, SKY_INDEX));
    pp_emit(&p, pp_nop(), pp_out(0));
    TRY(pp_end(&p));
    TRY(g2_raw_slot(34, p.words));

    pp_begin(&p);
    pp_emit(&p, pp_tex_aff(0, 1), pp_alu_i(PP_MAX, 0, 0, SKY_INDEX));
    pp_emit(&p, pp_nop(), pp_out(0));
    TRY(pp_end(&p));
    return g2_raw_slot(35, p.words);
}

/* Both views name the raster back page. The rest of each page stays as
 * painted by the stage lists. S0 supplies the row table, S1 the logo. */
static Cons32DeviceStatus setup(void)
{
    static const uint32_t object[16] = {TOP * 640 + LEFT, XY(WIDTH, HEIGHT), 640, BACK};
    static const uint32_t title[16] = {
        (LOGO_Y + 2 * TITLE_TOP) * 640 + LOGO_X, XY(TITLE_WIDTH, TITLE_ROWS), 640, BACK
    };
    Cons32G2List stage;
    uint32_t fence;

    TRY(demo2_logo_asset(&logo));
    TRY(demo2_palette());
    TRY(demo2_copper());
    TRY(g2_list_init(&stage));
    demo2_stage_list(&stage, 0);
    for (uint32_t i = 0; i < 2; i++) {
        if (!tables[i]) {
            TRY(g2_asset_alloc(sizeof(rows), CONS32_G2_ASSET_PAGE, &tables[i]));
        }
        TRY(g2_submit(&stage, CONS32_G2_FLIP | CONS32_G2_REBUILD, &fence));
    }
    TRY(g2_raw_begin());
    TRY(g2_raw_slot(3, object));
    TRY(g2_raw_slot(4, title));
    TRY(g2_raw_managed(5, logo, 0, LOGO_WIDTH, LOGO_HEIGHT, LOGO_WIDTH, CONS32_G2_INPUT8));
    return programs();
}

/* Same signed 24.8 edge walk and half-pixel rounding as LIBGFX bands. */
static void spans(const Cons32GfxBand *band, uint32_t plane)
{
    int32_t left = band->left + 127 - (LEFT + 1) * 256;
    int32_t right = band->right + 127 - LEFT * 256;
    uint32_t *dst = rows.bounds[plane] + 2 * (band->y - TOP);
    for (uint32_t i = 0; i < band->height; i++) {
        *dst++ = ((uint32_t)left & ~255u) | band->color;
        *dst++ = (uint32_t)(right >> 8);
        left += band->left_step;
        right += band->right_step;
    }
}

/* Clip each triangle's DRAW to its bounding box. Both halves of a
 * triangle share a plane. The body repeats for the two 120-row bands. */
static uint32_t *face(uint32_t *out, const Cons32GfxBand *bands, uint32_t count, uint32_t plane)
{
    int32_t x0 = WIDTH, x1 = 0;
    int32_t y0 = bands->y - TOP;
    int32_t y1 = y0;
    for (uint32_t i = 0; i < count; i++) {
        const Cons32GfxBand *b = &bands[i];
        int32_t last = (int32_t)b->height - 1;
        int32_t lo = b->left + (b->left_step < 0 ? b->left_step * last : 0);
        int32_t hi = b->right + (b->right_step > 0 ? b->right_step * last : 0);
        lo = ((lo + 127) >> 8) - LEFT;
        hi = ((hi + 127) >> 8) - LEFT;
        x0 = lo < x0 ? lo : x0;
        x1 = hi > x1 ? hi : x1;
        y1 += (int32_t)b->height;
        spans(b, plane);
    }
    if (x1 > x0) {
        *out++ = 0x10000000u | ((6u + plane) << 8); /* SURF S0 */
        *out++ = 0x14010100u; /* ROWTAB S0, U0..U1 */
        *out++ = 0x100u;
        *out++ = 0x20020000u; /* DRAW */
        *out++ = XY(x0, y0);
        *out++ = XY(x1 - x0, y1 - y0);
    }
    return out;
}

static Cons32DeviceStatus picture(uint32_t n)
{
    static const uint32_t title[] = {
        0x23000000,                          /* ENDB object */
        0x10000a00, 0x10000501,              /* SURF S0 scroll, S1 logo */
        0x12010012, 32768, 0x12010015, 32768, /* UNI PA,PD: 2x scene scale */
        0x12010017, TITLE_TOP << 16,          /* UNI REF_Y */
        0x14010100, 22, 0x11000123,          /* ROWTAB REF_X, PROG 35 */
        0x22010004, 32,                       /* BANDS title */
        0x20020000, 0, XY(TITLE_WIDTH, TITLE_ROWS), 0x23000000, 0
    };
    uint32_t list[64] = {
        0x22010003, 120, 0x11000122,         /* BANDS object, PROG 34 */
        0x20020000, 0, XY(WIDTH, HEIGHT),     /* DRAW backdrop */
        0x11000820                           /* PROG 32, nine words */
    };
    uint32_t *out = list + 7;
    uint32_t count, plane = 0;
    const Cons32GfxBand *bands = demo_face_bands(n, &count);
    memset(&rows, 0, sizeof(rows));
    for (uint32_t i = 0; i < count;) {
        uint32_t start = i;
        do {
            if (plane >= PLANES || bands[i].y < TOP || bands[i].y + bands[i].height > TOP + HEIGHT) {
                return CONS32_DEVICE_INVALID;
            }
            i++;
        } while (i < count && bands[i].color == bands[start].color);
        out = face(out, bands + start, i - start, plane++);
    }
    memcpy(out, title, sizeof(title));
    for (uint32_t y = 0; y < TITLE_ROWS; y++) {
        int32_t shift = demo_sine(6 * (TITLE_TOP + y / 2) + 7 * n) / 32;
        rows.scroll[y] = (uint32_t)shift << 16;
    }
    uint32_t asset = tables[n & 1u];
    TRY(g2_asset_upload(asset, 0, (const uint8_t *)&rows, sizeof(rows), NULL));
    for (uint32_t i = 0; i < PLANES; i++) {
        TRY(g2_raw_managed(6 + i, asset, i * sizeof(rows.bounds[0]), 8, HEIGHT, 8, CONS32_G2_INPUT8));
    }
    TRY(g2_raw_managed(10, asset, sizeof(rows.bounds), 4, TITLE_ROWS, 4, CONS32_G2_INPUT8));
    TRY(g2_raw_words(0, list, (uint32_t)(out - list) + sizeof(title) / 4));
    uint32_t fence;
    TRY(g2_raw_commit(CONS32_G2_RAW_FLIP_RASTER, &fence));
    return g2_frame_wait(fence, CONS32_G2_STARTED, 2000);
}

int demo_solid_v2(bool (*quit)(void))
{
    Cons32DeviceStatus status = g2_open(CONS32_G2_640, 0);
    if (status != CONS32_DEVICE_OK) {
        Print("COPBLIT: graphics device busy\n");
        return 1;
    }
    Print("COPBLIT. Q or Ctrl-C returns to the shell.\n");
    status = setup();
    for (uint32_t n = 0; status == CONS32_DEVICE_OK && !quit(); n++) {
        status = picture(n);
        if (status == CONS32_DEVICE_LOST) {
            status = g2_restore();
            if (status == CONS32_DEVICE_OK) {
                status = setup();
            }
        }
    }
    if (status) {
        Print("COPBLIT: presentation failed %d\n", status);
    }
    return g2_close() == CONS32_DEVICE_OK && !status ? 0 : 1;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
