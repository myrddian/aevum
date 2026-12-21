/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "internal.h"
#include <kernel.h>

/* PP job data to RAM. The kernel owns both DMA banks (ADR 0075), so a pull is the graphics
 * driver's DOWNLOAD request (ADR 0076), which pops the PP's data port as words arrive, for
 * privileged and protected programs alike. The plan needs no descriptors of its own. */
uint32_t g2_dma_plan(uint8_t *out, uint32_t bytes, bool fixed)
{
    (void)out;
    (void)fixed;
    return bytes / 4;
}

/* Outside the guard. Sets moved to the words now in out: all of them, or fewer when the PP
 * paused, which the caller asks for again; BUSY when none arrived. */
Cons32DeviceStatus g2_dma_pull(uint32_t bank, uint8_t *out, uint32_t words, uint32_t *moved)
{
    int32_t result;

    (void)bank;
    *moved = 0;
    result = DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_DOWNLOAD, (uint32_t)out, words, 0);
    if (result > 0) {
        *moved = (uint32_t)result;
        return CONS32_DEVICE_OK;
    }
    return result == KERR_BUSY ? CONS32_DEVICE_BUSY : CONS32_DEVICE_IO;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
