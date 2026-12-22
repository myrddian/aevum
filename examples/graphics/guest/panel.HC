/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum_gfx.h>
#include <kernel.h>

I32 main()
{
    U8 title[] = "AEVUM LIBGFX";
    if (gfx_open(AEVUM_GFX_DEFAULT, 0) != AEVUM_DEVICE_OK) {
        return 1;
    }
    if (gfx_palette_set(0, 0x101820u) != AEVUM_DEVICE_OK ||
        gfx_palette_set(1, 0x3282b8u) != AEVUM_DEVICE_OK ||
        gfx_palette_set(2, 0xf9e79fu) != AEVUM_DEVICE_OK ||
        gfx_palette_set(3, 0xe16055u) != AEVUM_DEVICE_OK ||
        gfx_fill(0, 0, 1024, 768, 0) != AEVUM_DEVICE_OK ||
        gfx_fill(312, 256, 400, 256, 1) != AEVUM_DEVICE_OK ||
        gfx_rect(312, 256, 400, 256, 2) != AEVUM_DEVICE_OK ||
        gfx_text(456, 280, title, sizeof(title) - 1, 2, AEVUM_GFX_TRANSPARENT) != AEVUM_DEVICE_OK ||
        gfx_fill(416, 328, 192, 104, 0) != AEVUM_DEVICE_OK ||
        gfx_line(432, 416, 591, 343, 3) != AEVUM_DEVICE_OK ||
        gfx_present(0) != AEVUM_DEVICE_OK) {
        return 1;
    }

    while (1) {
        if (KeyAvail()) {
            I32 key = GetChar();
            if (key == 'q' || key == 'Q' || key == 3) {
                return gfx_close() == AEVUM_DEVICE_OK ? 0 : 1;
            }
        }
        // A resumed V2 borrower restores its static picture on the next graphics call.
        gfx_wait_frame(0);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
