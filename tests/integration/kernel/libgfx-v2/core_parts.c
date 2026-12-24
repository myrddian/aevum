/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "core.h"

#define FILL_OPCODE 0x35000000u
#define RASTER_BACK_SURFACE 0x80001003u /* VALID, role 1, VRAM, 8 bpp */
#define OWNER_TRANSFER 192u
#define WAIT_LIMIT 600u

/* The claim and the stand-in session, then the raster back page as surface slot 1. */
int32_t core_begin(void)
{
    uint32_t raster[16] = {0, (768u << 16) | 1024u, 1024u, RASTER_BACK_SURFACE};

    CHECK(gfx2_stub_session() == 0);
    gfx2_slot_write(1, raster);
    CHECK(SLOT(1)[3] == RASTER_BACK_SURFACE && SLOT(1)[1] == 0x03000400u);
    return 0;
}

void core_empty(void)
{
    LIST[1] = JUMP_512;
}

/* The list becomes one FILL of 8 pixels at (x, 0) of the raster back page. */
void core_fill(uint32_t x, uint32_t color, uint32_t mode)
{
    uint32_t transfer[16] = {0, 1, 0, 0, 0, 0, 0, 0, 0};

    transfer[3] = x;
    transfer[6] = (1u << 16) | 8u;
    transfer[7] = color;
    transfer[8] = mode;
    gfx2_slot_write(OWNER_TRANSFER, transfer);
    LIST[2] = JUMP_512;
    LIST[1] = FILL_OPCODE | OWNER_TRANSFER;
}

/* Runs the PENDING span once the copy window has ended. */
int32_t core_settle(void)
{
    int32_t status = gfx2_commit_settle();

    for (uint32_t i = 0; status == AEVUM_DEVICE_PENDING && i < 100000u; i++) {
        TaskYield();
        status = gfx2_commit_settle();
    }
    return status == AEVUM_DEVICE_OK ? 0 : __LINE__;
}

int32_t core_started(uint32_t stamp)
{
    for (uint32_t i = 0; i < WAIT_LIMIT; i++) {
        if (gfx2_started(stamp)) {
            return 0;
        }
        WaitFrame();
    }
    return __LINE__;
}

void core_frames(uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        WaitFrame();
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
