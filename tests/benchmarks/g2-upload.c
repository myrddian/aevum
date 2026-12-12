/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../integration/kernel/libg2/probe.h"
#include "gfx-upload.h"
#include <cons32_gfx2.h>

static Cons32G2List list;
static Cons32G2Cmd copy;
static uint32_t asset;

static int32_t prepare(void)
{
    OK(g2_open(CONS32_G2_1024, 0));
    OK(g2_asset_alloc(MIB, CONS32_G2_ASSET_PAGE, &asset));
    OK(g2_asset_surface(asset, 64, 64, 64, CONS32_G2_8BPP));
    OK(g2_list_init(&list));
    copy.op = CONS32_G2_OP_COPY;
    copy.source = asset;
    copy.w = 64;
    copy.h = 64;
    list.first = &copy;
    return 0;
}

/* Start the locked sample at a reproducible phase, just after committing a reader of
 * the first page. The upload has to retry OPEN until publication. Count the refusals. */
static int32_t upload(uint32_t bytes, uint32_t offset, bool locked)
{
    uint32_t fence, done;
    const uint8_t *data = (uint8_t *)source + offset;
    WaitFrame();
    if (locked) {
        OK(g2_submit(&list, CONS32_G2_FLIP, &fence));
    }
    uint32_t before = *CONS32_GFX2_UPLOAD_REFUSALS;
    uint32_t start = TimeEdges();
    OK(g2_asset_upload(asset, 0, data, bytes, &done));
    uint32_t edges = TimeEdges() - start;
    uint32_t refused = *CONS32_GFX2_UPLOAD_REFUSALS - before;
    CHECK(done == bytes);
    Print("gb %u %u %u %u %u\n", bytes, offset, locked, edges, refused);
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
