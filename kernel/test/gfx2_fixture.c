/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_fixture.h"

#include "../gfx_device.h"

#define FILL_BASE 0x600000u /* VRAM no display page uses: the kernel v8 save reserve */
#define FILL_SIZE AEVUM_PACK_XY(1024, 512)
#define FILL_COUNT 18u
#define FILL_OP 0x35000020u /* FILL with the transfer descriptor in slot 32 */
#define SURFACE_8BPP_VALID 0x80000003u

/* The device fills 16 bytes an edge, so each FILL takes 32,768 edges and FILL_COUNT of them
 * 589,824. */
void gfx2_fill_load(void)
{
    volatile uint32_t *surface = AEVUM_GFX2_SLOT(1);
    volatile uint32_t *fill = AEVUM_GFX2_SLOT(32);

    gfx_device_zero_set();
    surface[0] = FILL_BASE;
    surface[1] = FILL_SIZE;
    surface[2] = 1024u;
    surface[3] = SURFACE_8BPP_VALID;
    fill[1] = 1;
    fill[6] = FILL_SIZE;
    fill[7] = 7;
    for (uint32_t i = 0; i < FILL_COUNT; i++) {
        AEVUM_GFX2_LIST[i] = FILL_OP;
    }
}

bool gfx2_fill_commit(uint32_t control)
{
    gfx2_fill_load();
    *AEVUM_GFX2_CONTROL = AEVUM_GFX2_STOP | AEVUM_GFX2_ONCE;
    *AEVUM_GFX2_COMMIT = 1;
    while (AEVUM_GFX2_COMMIT_STATE(*AEVUM_GFX2_STATUS) == AEVUM_GFX2_COMMIT_VALIDATING) {
        TaskYield();
    }
    if (AEVUM_GFX2_COMMIT_STATE(*AEVUM_GFX2_STATUS) != AEVUM_GFX2_COMMIT_PENDING) {
        return false;
    }
    *AEVUM_GFX2_CONTROL = control;
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
