/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Smooth text on the GPU: the smooth 8 x 16 font as a tile atlas for tile_text.HC's program, and the
// palette ramps its shades remap through. A glyph's pixel of coverage c (0 to 15) holds shade
// 1 + c * 14 / 15 in the opaque half of the atlas, and in the transparent half that shade, or 0, which
// KEY drops, for c = 0. A smooth style's bank remaps shade n to the loaded palette entry nearest in RGB
// to bg + (fg - bg) * (n - 1) / 14, so shade 1 is bg and shade 15 is fg.
#include "../../build/font8x16_smooth.h"

#define SMOOTH_RAMPS 16

class SmoothRamp {
    U32 era;       // screen_era when it was made, 0 for none
    U8 fg, bg;
    U8 index[16];  // shade n's palette entry; entry 0 is unused
};

static CoreResource smooth_tiles;
static CoreView smooth_src;
static U32 smooth_atlas[2 * TILE_WORDS];
static class SmoothRamp smooth_ramps[SMOOTH_RAMPS];
static I32 smooth_next; // the ramp a miss replaces

// When the display opens, after TileOpen: the atlas, built once, uploaded and viewed as the font's is.
static I32 SmoothOpen(Bool boot)
{
    CoreSurface a = {0, 256, 256, 128, 4, CORE_INPUT, CORE_MANAGED, 0};
    I32 status;

    for (I32 j = 0; boot && j < TILE_WORDS; j++) {
        const U8 *row = cons32_smooth_font + 4 * j;
        U32 solid = 0;
        U32 keyed = 0;
        for (I32 x = 0; x < 8; x++) {
            U32 cover = (row[x >> 1] >> ((x & 1) << 2)) & 15;
            U32 shade = 1 + cover * 14 / 15;
            solid |= shade << (x * 4);
            keyed |= (cover ? shade : 0) << (x * 4);
        }
        smooth_atlas[j] = solid;
        smooth_atlas[j + TILE_WORDS] = keyed;
    }
    if ((boot && (status = core_alloc(display, CORE_VRAM, sizeof(smooth_atlas), 0, &smooth_tiles))) ||
        (status = core_upload(display, smooth_tiles, 0, (U8 *)smooth_atlas, sizeof(smooth_atlas), NULL))) {
        return status;
    }
    return core_view(display, smooth_tiles, &a, &smooth_src);
}

static U32 SmoothDistance(U32 a, U32 b)
{
    I32 red = (I32)(a >> 16 & 255) - (I32)(b >> 16 & 255);
    I32 green = (I32)(a >> 8 & 255) - (I32)(b >> 8 & 255);
    I32 blue = (I32)(a & 255) - (I32)(b & 255);
    return red * red + green * green + blue * blue;
}

// The loaded palette entry nearest rgb. A tie goes to bg, then fg, then the lowest entry.
static U8 SmoothNearest(U32 rgb, U8 fg, U8 bg)
{
    U8 best = bg;
    U32 least = SmoothDistance(rgb, screen_rgb[bg]);
    U32 d = SmoothDistance(rgb, screen_rgb[fg]);

    if (d < least) {
        best = fg;
        least = d;
    }
    for (I32 i = 0; i < 256 && least; i++) {
        if ((screen_loaded[i >> 5] >> (i & 31) & 1) && (d = SmoothDistance(rgb, screen_rgb[i])) < least) {
            best = i;
            least = d;
        }
    }
    return best;
}

// One channel of bg + (fg - bg) * (n - 1) / 14.
static U32 SmoothMix(U32 fg, U32 bg, I32 shift, I32 n)
{
    I32 low = bg >> shift & 255;
    I32 high = fg >> shift & 255;
    return (U32)(low + (high - low) * (n - 1) / 14) << shift;
}

// The ramp for fg on bg, made on a miss and kept until the palette changes or it is replaced.
static U8 *SmoothRampFor(U8 fg, U8 bg)
{
    for (I32 i = 0; i < SMOOTH_RAMPS; i++) {
        class SmoothRamp *r = &smooth_ramps[i];
        if (r->era == screen_era && r->fg == fg && r->bg == bg) {
            return r->index;
        }
    }
    class SmoothRamp *r = &smooth_ramps[smooth_next];
    smooth_next = (smooth_next + 1) % SMOOTH_RAMPS;
    U32 high = screen_rgb[fg];
    U32 low = screen_rgb[bg];
    r->era = screen_era;
    r->fg = fg;
    r->bg = bg;
    r->index[0] = 0;
    for (I32 n = 1; n < 16; n++) {
        U32 rgb = SmoothMix(high, low, 16, n) | SmoothMix(high, low, 8, n) | SmoothMix(high, low, 0, n);
        r->index[n] = SmoothNearest(rgb, fg, bg);
    }
    return r->index;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
