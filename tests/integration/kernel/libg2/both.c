/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <aevum_g2.h>
#include <aevum_gfx.h>
#include <kernel.h>

#define CONTROL ((volatile uint32_t *)0xF005C304u) /* GFX_CONTROL */

/* both_libraries: a program linked with build/libgfx.o and build/libg2.o links, since each
 * library exports only its own names (spec/abi/libg2-v1.md#names-and-build). Run on a V2
 * machine, g2_open after a successful gfx_open returns BUSY, by the kernel's GraphicsOwned. */
int main(void)
{
    if (gfx_open(AEVUM_GFX_BUFFERED_1024, 0) != AEVUM_DEVICE_OK) {
        Print("LIBG2 both: gfx_open failed\n");
        return 1;
    }
    uint32_t control = *CONTROL, raster = *AEVUM_VIDEO_RASTER, mode = *AEVUM_MODE;
    AevumDeviceStatus status = g2_open(AEVUM_G2_1024, 0);
    bool untouched = *CONTROL == control && *AEVUM_VIDEO_RASTER == raster && *AEVUM_MODE == mode;
    (void)gfx_close();
    Print("LIBG2 both: g2_open %d\n", status);
    return status == AEVUM_DEVICE_BUSY && untouched ? 0 : 1;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
