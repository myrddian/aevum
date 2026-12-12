/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../integration/kernel/libgfx/probe.h"
#include "gfx-upload.h"

static int32_t prepare(void)
{
    OK(gfx_open(CONS32_GFX_BUFFERED_1024, 0));
    return 0;
}

/* The V1 scratch bitmap is smaller than 1 MiB. Stream successive 64 KiB chunks
 * through one reusable bitmap in that case. There is no upload window on V1. */
static int32_t upload(uint32_t bytes, uint32_t offset, bool locked)
{
    uint32_t bitmap;
    uint32_t chunk = bytes > 65536u ? 65536u : bytes;
    uint32_t width = chunk > 1024u ? 1024u : chunk;
    const uint8_t *data = (uint8_t *)source + offset;
    CHECK(!locked);
    /* In the compatibility run give each large sample its own replay log.
     * Otherwise two 1 MiB payloads plus headers exhaust it during the second. */
    if (bytes == MIB) {
        Cons32GfxCaps caps;
        OK(gfx_caps(&caps));
        if (caps.driver == CONS32_GFX_DRIVER_V2) {
            OK(gfx_close());
            OK(prepare());
        }
    }
    OK(gfx_bitmap_alloc(width, chunk / width, &bitmap));
    WaitFrame();
    uint32_t start = TimeEdges();
    for (uint32_t sent = 0; sent < bytes; sent += chunk) {
        OK(gfx_bitmap_upload(bitmap, data + sent, chunk, width));
    }
    uint32_t edges = TimeEdges() - start;
    OK(gfx_bitmap_free(bitmap));
    Print("gb %u %u 0 %u -\n", bytes, offset, edges);
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
