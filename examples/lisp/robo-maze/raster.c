/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "raster.h"
#include "../../../system/include/software_font.h"
#include "view.h"
#include <string.h>
#include <kernel.h>

enum { GLYPHS = 608, COLS = 128, ROWS = 48 };
static uint8_t font[GLYPHS][16];
static uint32_t masks[256][2];
static uint32_t grid[ROWS][COLS];
static uint8_t left[ROWS], right[ROWS];
static bool title_screen;
static uint32_t map_epoch;
bool rm_compact;

bool rm_raster_start(bool title)
{
    /* The compact game edits only changed cells, independently of the
     * title art, floor and sprites. LIBGFX direct mode carries dirty areas
     * forward between physical flips so all passes share one logical page. */
    rm_compact =
        (*AEVUM_IRQ_ENABLE & (1u << 8)) && AEVUM_COMPACT_PROFILE(*AEVUM_SYSTEM_FEATURES);
    uint32_t mode = rm_compact ? AEVUM_GFX_DIRECT_1024 : AEVUM_GFX_BUFFERED_1024;
    if (gfx_open(mode, 0) != AEVUM_DEVICE_OK) {
        return false;
    }
    if (!rm_compact) {
        map_epoch = GraphicsEpoch();
        memset(grid, 0xff, sizeof(grid));
    }
    if (rm_compact) {
        title_screen = title;
        for (uint32_t n = 0; n < 256; n++) {
            for (uint32_t bit = 0; bit < 8; bit++) {
                if (n & (128u >> bit)) {
                    masks[n][bit / 4] |= 255u << (8 * (bit % 4));
                }
            }
        }
        const volatile uint8_t *bits = software_font();
        for (uint32_t i = 0; i < 4096; i++) {
            font[i / 16][i % 16] = bits[i];
        }
        memset(grid, 0, sizeof(grid));
        memset(left, COLS, sizeof(left));
        memset(right, 0, sizeof(right));
    }
    return true;
}

uint8_t rm_font_byte(uint32_t offset)
{
    return rm_compact ? font[offset / 16][offset % 16] : AEVUM_GLYPH_RAM[offset];
}

/* V2's mouse always reports 640 x 480 positions, so they are scaled to this 1024 x 768 raster. */
void rm_pointer(uint32_t event, int *x, int *y)
{
    *x = event & 1023;
    *y = (event >> 10) & 1023;
    if (rm_compact) {
        *x = (*x * 1023 + 319) / 639;
        *y = (*y * 767 + 239) / 479;
    }
}

static void dirty(uint32_t x, uint32_t y)
{
    if (x < left[y]) {
        left[y] = x;
    }
    if (x >= right[y]) {
        right[y] = x + 1;
    }
}

AevumDeviceStatus rm_font_load(uint32_t first, const uint8_t *data, uint32_t bytes)
{
    if (!rm_compact) {
        return gfx_glyph_load(first, data, bytes);
    }
    if (first >= GLYPHS || bytes > (GLYPHS - first) * 16) {
        return AEVUM_DEVICE_INVALID;
    }
    memcpy(font[first], data, bytes);
    for (uint32_t y = 0; y < ROWS; y++) {
        for (uint32_t x = 0; x < COLS; x++) {
            uint32_t index = grid[y][x] & 4095;
            if (index >= first && index - first < (bytes + 15) / 16) {
                dirty(x, y);
            }
        }
    }
    return AEVUM_DEVICE_OK;
}

AevumDeviceStatus rm_cells(uint32_t x, uint32_t y, const uint32_t *cells, uint32_t count)
{
    if (!rm_compact) {
        /* Full-profile glyphs have a separate map. This program is its
         * only writer. A display handover invalidates all prior cells. */
        if (x >= COLS || y >= ROWS || count > COLS - x) {
            return gfx_glyph_cells(x, y, cells, count);
        }
        uint32_t epoch = GraphicsEpoch();
        if (epoch != map_epoch) {
            memset(grid, 0xff, sizeof(grid));
            map_epoch = epoch;
        }
        uint32_t *row = &grid[y][x];
        while (count && *row == *cells) {
            row++;
            cells++;
            x++;
            count--;
        }
        while (count && row[count - 1] == cells[count - 1]) {
            count--;
        }
        if (!count) {
            return AEVUM_DEVICE_OK;
        }
        AevumDeviceStatus status = gfx_glyph_cells(x, y, cells, count);
        if (!status) {
            memcpy(row, cells, count * 4u);
        }
        return status;
    }
    if (y >= ROWS || x >= COLS || count > COLS - x) {
        return AEVUM_DEVICE_INVALID;
    }
    for (uint32_t i = 0; i < count; i++) {
        uint32_t cell = cells[i];
        if ((cell & 4095) >= GLYPHS) {
            return AEVUM_DEVICE_INVALID;
        }
        if (cell == grid[y][x + i]) {
            continue;
        }
        /* Blank transparent rows at setup leave the painted artwork alone. */
        if (grid[y][x + i] || (cell & 0x10000fff) != 0x10000020) {
            dirty(x + i, y);
        }
        grid[y][x + i] = cell;
    }
    return AEVUM_DEVICE_OK;
}

/* Closing the editor or manual restores the floor from the tile atlas.
 * Transparent spaces over the bay must leave that restored raster intact. */
static bool exposed_floor(uint32_t x, uint32_t y)
{
    return !title_screen && x >= BAY_X / 8 && x < BAY_X / 8 + FLOOR_W * 4 && y >= BAY_Y / 16 &&
           y < BAY_Y / 16 + FLOOR_H * 2 && (grid[y][x] & 0x10000fff) == 0x10000020;
}

static bool row_pixels(uint32_t y, uint32_t begin, uint32_t end)
{
    static uint32_t strip[16 * 1024 / 4];
    uint32_t width = (end - begin) * 8;
    if (title_screen && y == 16) {
        uint8_t caption[COLS];
        for (uint32_t x = 0; x < COLS; x++) {
            caption[x] = grid[y][x];
        }
        return gfx_text(0, y * 16, caption, COLS, 35, AEVUM_GFX_TRANSPARENT) == AEVUM_DEVICE_OK;
    }
    for (uint32_t x = begin; x < end; x++) {
        uint32_t cell = grid[y][x];
        uint8_t ink = cell >> 12;
        uint8_t paper = cell >> 20;
        if (cell & (1u << 28)) {
            paper = x >= 88 && y >= 9 && y < 39 ? 33 : y == 41 ? 40 : 32;
        }
        /* One word per four indexed pixels. The glyph mask selects
         * foreground bytes without branching for each individual dot. */
        uint32_t bg = paper * 0x01010101u;
        uint32_t delta = bg ^ (ink * 0x01010101u);
        uint32_t *dst = strip + (x - begin) * 2;
        const uint8_t *glyph = font[cell & 4095];
        for (uint32_t row = 0; row < 16; row++) {
            const uint32_t *mask = masks[glyph[row]];
            dst[0] = bg ^ (delta & mask[0]);
            dst[1] = bg ^ (delta & mask[1]);
            dst += width / 4;
        }
    }
    return gfx_raster_copy(begin * 8, y * 16, (const uint8_t *)strip, width, width, 16) ==
           AEVUM_DEVICE_OK;
}

bool rm_flush(void)
{
    bool changed = false;
    if (rm_compact) {
        for (uint32_t y = 0; y < ROWS; y++) {
            uint32_t x = left[y];
            while (x < right[y]) {
                if (exposed_floor(x, y)) {
                    x++;
                    continue;
                }
                uint32_t begin = x++;
                while (x < right[y] && !exposed_floor(x, y)) {
                    x++;
                }
                if (!row_pixels(y, begin, x)) {
                    return false;
                }
                changed = true;
            }
            left[y] = COLS;
            right[y] = 0;
        }
    }
    return !changed || gfx_present(NULL) == AEVUM_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
