/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Two 8x8 map entries per glyph. The second half of the atlas has
// zero paper. KEY tests that raw nibble before REMAP, leaving all
// 256 palette indices available to the theme.
#define TILE_HALF 512
#define TILE_BANKS 16
#define TILE_WORDS (256 * GUI_CELL_H)
static CoreProgram tile_prog;
static CoreBinding print_text;
static CoreResource tiles, tilemap;
static CoreView font_src, map_src;
static U32 atlas[2 * TILE_WORDS];
static U16 entries[COMPACT_ROWS][2 * GUI_COLUMNS];
static U8 colors[256];
static U32 styles[TILE_BANKS], style_count, recent_style;

static I32 TileOpen(Bool boot)
{
    // TILE R0,S0,S1 | KEY R0,0 then REMAP R0,R0,T0 and OUT R0.
    U32 code[6] = {0x20020000u, 0x40080000u, 0, 0x48080000u, 0, 0x5c000000u};
    CoreSurface a = {0, 256, 256, 128, 4, CORE_INPUT, CORE_MANAGED, 0};
    CoreSurface b = {0, 256, 96, 256, 8, CORE_MAP, CORE_MANAGED, 0};
    const volatile U8 *font = software_font();
    for (I32 j = 0; j < TILE_WORDS; j++) {
        U32 bits = font[j];
        U32 word = 0;
        for (I32 x = 0; x < 8; x++) {
            word |= ((bits & (128u >> x)) ? 1u : 2u) << (x * 4);
        }
        atlas[j] = word;
        atlas[j + TILE_WORDS] = word & 0x11111111u;
    }
    I32 status;
    if ((boot && (status = core_alloc(display, CORE_VRAM, sizeof(atlas), 0, &tiles))) ||
        (boot && (status = core_alloc(display, CORE_VRAM, sizeof(entries), 0, &tilemap))) ||
        (status = core_upload(display, tiles, 0, (U8 *)atlas, sizeof(atlas), NULL)) ||
        (status = core_view(display, tiles, &a, &font_src)) ||
        (status = core_view(display, tilemap, &b, &map_src)) ||
        (!tile_prog && (status = core_program(display, CORE_PP_V1, code, 3, &tile_prog))) ||
        (status = core_bind(display, tile_prog, &print_text)) ||
        (status = core_bind_surface(display, print_text, 0, font_src)) ||
        (status = core_bind_surface(display, print_text, 1, map_src))) {
        return status;
    }
    // U17 selects 128 x 128 addressing. Only 96 tile rows are visible.
    return core_bind_uniform(display, print_text, 17, 0xa0);
}

static I32 TileBank(U32 style)
{
    U32 k = 0;
    while (k < style_count && styles[k] != style) {
        k++;
    }
    if (k == style_count && k < TILE_BANKS) {
        styles[style_count++] = style;
        colors[k * 16 + 1] = style & 255;
        colors[k * 16 + 2] = style >> 8;
    }
    return k;
}

// A retained console row already has both tile indices. Move them
// alongside the cell shadow while scrolling a wide run. A second
// edit to this line always sends it back through normal conversion.
static Bool TileMove(I32 to, I32 from, I32 x, I32 w)
{
    if (compact_row[to].right || compact_row[from].right ||
        compact_row[to].fallback || compact_row[from].fallback) {
        return false;
    }
    U16 *dst = entries[to] + x;
    U16 *src = entries[from] + x;
    memcpy(dst, src, w * 2);
    memcpy(dst + GUI_COLUMNS, src + GUI_COLUMNS, w * 2);
    return true;
}

static U0 TileUpdate(I32 y)
{
    class RasterRow *r = &compact_row[y];
    if (r->mapped) {
        return;
    }
    U32 *row = compact_cells + y * GUI_COLUMNS;
    U16 *map = entries[y];
    U32 k = recent_style;
    I32 left = r->fallback ? 0 : r->left;
    I32 end = r->fallback ? GUI_COLUMNS : r->right;
    r->fallback = false;
    for (I32 x = left; x < end; x++) {
        U32 cell = row[x];
        U32 style = (cell >> 12) & 65535;
        if (k >= style_count || styles[k] != style) {
            k = TileBank(style);
            if (k == TILE_BANKS) {
                // Leave only the base layer below this row's keyed upload.
                U32 blank = TILE_HALF + 2 * ' ';
                __builtin_fillw((U32 *)map, blank | (blank << 16), GUI_COLUMNS);
                r->fallback = true;
                FallbackUpload(y);
                return;
            }
        }
        U32 tile = ((cell & 255) << 1) | (k << 12);
        if (cell & COMPACT_TRANSPARENT) {
            tile += TILE_HALF;
        }
        map[x] = tile;
        map[x + GUI_COLUMNS] = tile + 1;
    }
    recent_style = k;
}

static U0 ListWait(); // display_v2.HC

// Upload consecutive rows as one block before the first draw pins the map. Lists submitted ahead of
// the frame may name the map through the text programs' bindings, and the device refuses an upload
// into it until they have run (ruling R18): they are waited for first.
static U0 TileUpload()
{
    ListWait();
    for (I32 y = 0; y < COMPACT_ROWS && !failure;) {
        if (!compact_row[y].right) {
            y++;
            continue;
        }
        I32 start = y;
        while (y < COMPACT_ROWS && compact_row[y].right && !failure) {
            TileUpdate(y++);
        }
        if (!failure) {
            U32 bytes = sizeof(entries[0]);
            failure = core_upload(display, tilemap, start * bytes, (U8 *)entries[start], (y - start) * bytes, NULL);
        }
    }
    if (!failure) {
        failure = core_bind_remap(display, print_text, 0, colors);
    }
}

static U0 TileDraw(CoreRect rect)
{
    if (!rect.w || failure) {
        return;
    }
    CoreView dest = BandTarget(composite, rect);
    U32 offset = rect.x | (rect.y << 16);
    CoreRect area = {0, 0, rect.w, rect.h};
    if (failure || (failure = core_bind_uniform(display, read_base, 16, offset)) ||
        (failure = core_bind_uniform(display, print_text, 16, offset)) ||
        (failure = core_begin_bands(&draft, dest, 0)) ||
        (failure = core_draw(&draft, read_base, area)) ||
        (failure = core_draw(&draft, print_text, area)) ||
        (failure = core_end_bands(&draft))) {
        return;
    }
    for (I32 y = rect.y / GUI_CELL_H; y < (rect.y + rect.h) / GUI_CELL_H && !failure; y++) {
        if (compact_row[y].fallback) {
            FallbackDraw(y);
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
