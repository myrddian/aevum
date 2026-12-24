/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_TEST_LIBGFX_V2_LONG_FRAME_H
#define AEVUM_TEST_LIBGFX_V2_LONG_FRAME_H

#include "core.h"

#define LONG_FILLS 96u

/* Starts a no-flip frame that draws over several blanks: LONG_FILLS fills of 640 x 480 in
 * raster surface slot 1. The library keeps its own frames short, so the list is written here. */
static int32_t long_frame(uint32_t *stamp)
{
    uint32_t transfer[16] = {0, 1, 0, 0, 0, 0, (480u << 16) | 640u, 4};

    gfx2_slot_write(192, transfer);
    for (uint32_t i = 0; i < LONG_FILLS; i++) {
        LIST[1u + i] = 0x350000C0u;
    }
    LIST[1u + LONG_FILLS] = JUMP_512;
    OK(gfx2_commit(GFX2_PART_OWNER, 0, stamp));
    return gfx2_wait(*stamp, AEVUM_GFX_FRAME_STARTED, 0xffffffffu);
}

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
