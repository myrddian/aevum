/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "epoch.h"

#include <cons32_gfx2.h>

/* device_lost (kernel v15, a prototype of ADR 0070 decision 3): the device loses its state while
 * the session owns the screen. The emulator's test strobe, GFX_CONTROL bit 3, stands in for a
 * severe fault and raises GFX_STATUS bit 11. The session's next call that tests the epoch is
 * LOST: the kernel has acknowledged the bit, emptied its page tracker and raised the epoch once,
 * with the session still the owner. A fence from before is LOST, every asset is marked lost, and
 * after g2_restore a frame draws and publishes again. */

#define LOST_TEST 8u /* the emulator's strobe; a device ignores it */

static uint32_t losts(void)
{
    uint32_t stats[CONS32_LOCKS_STATS];

    (void)GraphicsLocks(0, stats);
    return stats[CONS32_LOCKS_LOSTS];
}

int32_t epoch_device_lost(uint32_t asset)
{
    uint32_t colour = 0x2468acu, fence = 0, again = 0;
    Cons32G2Asset info;

    OK(epoch_long_part(&fence));
    uint32_t epoch = GraphicsEpoch();
    uint32_t before = losts();
    *CONS32_GFX2_CONTROL = (*CONS32_GFX2_CONTROL & (CONS32_GFX2_STOP | CONS32_GFX2_ONCE)) | LOST_TEST;
    CHECK(g2_palette_set(0, 9u, &colour, 1u) == CONS32_DEVICE_LOST);
    CHECK((*CONS32_GFX2_STATUS & CONS32_GFX2_LOST) == 0);
    CHECK(GraphicsEpoch() == epoch + 1u && GraphicsOwned() == 1 && losts() == before + 1u);
    CHECK(g2_frame_wait(fence, CONS32_G2_PUBLISHED, EPOCH_FOREVER) == CONS32_DEVICE_LOST);
    OK(g2_asset_info(asset, &info));
    CHECK(info.lost == 1u);
    OK(g2_restore());
    OK(g2_palette_set(0, 9u, &colour, 1u));
    OK(epoch_long_part(&again));
    OK(g2_frame_wait(again, CONS32_G2_PUBLISHED, EPOCH_FOREVER));
    CHECK(GraphicsEpoch() == epoch + 1u);
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
