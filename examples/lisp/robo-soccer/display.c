/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "ui.h"

#include <cons32_gfx.h>
#include <stddef.h>

bool soccer_display_text(int32_t x, int32_t y, const char *text, uint32_t length, uint32_t color)
{
    return gfx_text(x, y, (const uint8_t *)text, length, color, CONS32_GFX_TRANSPARENT) ==
           CONS32_DEVICE_OK;
}

bool soccer_view_fill(int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t color)
{
    return gfx_fill(x, y, w, h, color) == CONS32_DEVICE_OK;
}

bool soccer_view_present(void)
{
    return gfx_present(NULL) == CONS32_DEVICE_OK;
}

bool soccer_display_open(const uint32_t *colors, uint32_t count)
{
    if (gfx_open(CONS32_GFX_BUFFERED_640, CONS32_GFX_HIDDEN) != CONS32_DEVICE_OK) {
        return false;
    }
    soccer_pitch_raster = false;
    for (uint32_t i = 0; i < count; i++) {
        if (gfx_palette_set(INK + i, colors[i]) != CONS32_DEVICE_OK) {
            gfx_close();
            return false;
        }
    }
    return true;
}

bool soccer_display_reveal(void)
{
    return gfx_reveal() == CONS32_DEVICE_OK;
}

bool soccer_display_wait(void)
{
    return gfx_wait_frame(NULL) == CONS32_DEVICE_OK;
}

void soccer_display_close(void)
{
    gfx_close();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
