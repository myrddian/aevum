/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Smooth text on the GPU: the smooth 8 x 16 font as a tile atlas for tile_text.HC's program, and the
// palette shades its coverage remaps through (ruling R7b, 2026-12-19).
//
// A glyph's pixel of coverage c (0 to 15) holds nibble 1 + c * 14 / 15 in the opaque half of the atlas,
// and in the transparent half that nibble, or 0, which KEY drops, for c = 0. A smooth style's bank maps
// the 15 nibbles evenly onto 5 levels: paper, three shades 1/4, 2/4 and 3/4 of the way from paper to
// ink, and ink.
//
// The shades live in a pool of palette entries 16 to 30, which nothing else loads (theme 0-15, sky
// 32-63, workstation art 64-95, shadow tints 96-255): five (fg, bg) pairs of three entries, entry 31
// unused. A pair keeps its entries while lists use it; the current list's pairs are pinned, and a new
// pair takes a free entry set or the least recently used unpinned one. A pair that finds the pool full
// is drawn thresholded, ink where the coverage is 8 or more and paper elsewhere, as in software. The
// entries' colours are made again from the loaded RGB whenever the GUI loads palette entries, so a
// theme change rewrites them. Under a window shadow a pool entry takes the tint of its pair's paper
// (shades 1/4 and 2/4) or ink (3/4), through the shadow remaps (shadows.HC).
#include "../../build/font8x16_smooth.h"

#define SMOOTH_POOL 16 // the pool's first palette entry
#define SMOOTH_PAIRS 5

class SmoothPair {
    Bool live;
    U8 fg, bg;
    U32 used; // smooth_clock when a list last used it
};

static CoreResource smooth_tiles;
static CoreView smooth_src;
static U32 smooth_atlas[2 * TILE_WORDS];
static class SmoothPair smooth_pairs[SMOOTH_PAIRS];
static U32 smooth_pinned; // a bit for each pair the current list uses
static U32 smooth_clock;

static U0 ShadowPool();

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

// One channel of bg + (fg - bg) * j / 4.
static U32 SmoothMix(U32 fg, U32 bg, I32 shift, I32 j)
{
    I32 low = bg >> shift & 255;
    I32 high = fg >> shift & 255;
    return (U32)(low + (high - low) * j / 4) << shift;
}

// Loads pair p's three shades into the display palette.
static U0 SmoothShades(I32 p)
{
    class SmoothPair *s = &smooth_pairs[p];
    U32 high = screen_rgb[s->fg];
    U32 low = screen_rgb[s->bg];
    U32 rgb[3];

    for (I32 j = 1; j <= 3; j++) {
        rgb[j - 1] = SmoothMix(high, low, 16, j) | SmoothMix(high, low, 8, j) | SmoothMix(high, low, 0, j);
    }
    if (!failure) {
        failure = core_palette(display, 0, SMOOTH_POOL + 3 * p, rgb, 3);
    }
}

// After the GUI loads palette entries: every live pair's shades from the colours now loaded.
static U0 SmoothRefresh()
{
    for (I32 p = 0; p < SMOOTH_PAIRS; p++) {
        if (smooth_pairs[p].live) {
            SmoothShades(p);
        }
    }
}

// The shadow remaps' entries for the pool: each shade takes the tint of its pair's paper or ink.
static U0 SmoothShadowMap(U8 *soft, U8 *deep)
{
    for (I32 p = 0; p < SMOOTH_PAIRS; p++) {
        class SmoothPair *s = &smooth_pairs[p];
        for (I32 j = 0; j < 3; j++) {
            I32 entry = SMOOTH_POOL + 3 * p + j;
            U8 source = j == 2 ? s->fg : s->bg;
            soft[entry] = s->live ? soft[source] : entry;
            deep[entry] = s->live ? deep[source] : entry;
        }
    }
}

// A list starts with no pair pinned.
static U0 SmoothBegin()
{
    smooth_pinned = 0;
}

// The unpinned pair a new one replaces: a free one, else the least recently used, or -1.
static I32 SmoothVictim()
{
    I32 found = -1;
    for (I32 p = 0; p < SMOOTH_PAIRS; p++) {
        class SmoothPair *s = &smooth_pairs[p];
        if (smooth_pinned & 1u << p) {
            continue;
        }
        if (!s->live) {
            return p;
        }
        if (found < 0 || s->used < smooth_pairs[found].used) {
            found = p;
        }
    }
    return found;
}

// The pool pair for fg on bg, pinned for the current list, or -1 when every pair is pinned.
static I32 SmoothPairFor(U8 fg, U8 bg)
{
    I32 found = -1;
    for (I32 p = 0; p < SMOOTH_PAIRS && found < 0; p++) {
        class SmoothPair *s = &smooth_pairs[p];
        if (s->live && s->fg == fg && s->bg == bg) {
            found = p;
        }
    }
    if (found < 0) {
        found = SmoothVictim();
        if (found < 0) {
            return -1;
        }
        smooth_pairs[found].live = true;
        smooth_pairs[found].fg = fg;
        smooth_pairs[found].bg = bg;
        SmoothShades(found);
        ShadowPool();
    }
    smooth_pairs[found].used = ++smooth_clock;
    smooth_pinned |= 1u << found;
    return found;
}

// A smooth style's bank: nibble n (1 to 15) on level (n - 1) * 4 / 14, rounded, of paper, the pair's
// three shades and ink, or thresholded when the pool is full.
static U0 SmoothRamp(U8 *bank, U8 fg, U8 bg)
{
    I32 p = fg == bg ? -1 : SmoothPairFor(fg, bg);

    bank[0] = 0;
    for (I32 n = 1; n < 16; n++) {
        I32 level = ((n - 1) * 4 + 7) / 14;
        if (p < 0 || level == 0 || level == 4) {
            bank[n] = (p < 0 ? n >= 8 : level == 4) ? fg : bg;
        } else {
            bank[n] = SMOOTH_POOL + 3 * p + level - 1;
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
