/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "storage.h"

/* Upload data are owned by a frozen specialist. A failed submission starts each
 * place over on retry, even if G2 transferred part of its previous revision. */
bool gc_defer_upload(CoreResource res, uint32_t offset, const uint8_t *bytes, uint32_t count,
                     uint32_t rows, uint32_t stride)
{
    GcAllocation *a = gc_allocation(res);
    if (!gc_state.token || !a || !a->asset || !count || !rows || ((offset | count | stride) & 3u) ||
        stride < count || offset > a->bytes || count > a->bytes - offset ||
        rows - 1u > (a->bytes - offset - count) / stride || !gc_bytes(bytes, count * rows)) {
        return false;
    }
    if (gc_state.draft.uploads == GC_UPLOADS) {
        return gc_shortage(CORE_POOL, 1, 0);
    }
    GcUpload *u = &gc_state.upload[gc_state.draft.uploads++];
    u->resource = res;
    u->offset = offset;
    u->count = count;
    u->rows = rows;
    u->stride = stride;
    u->bytes = bytes;
    return true;
}

Cons32DeviceStatus gc_uploads(void)
{
    for (uint32_t i = 0; i < gc_state.draft.uploads; i++) {
        GcUpload *u = &gc_state.upload[i];
        uint32_t asset = gc_allocation(u->resource)->asset;
        for (uint32_t row = 0; row < u->rows; row++) {
            uint32_t done = 0;
            Cons32DeviceStatus status = g2_asset_upload(asset, u->offset + row * u->stride,
                                                        u->bytes + row * u->count, u->count, &done);
            gc_state.status.uploaded_bytes += done;
            if (status != CONS32_DEVICE_OK) {
                return status;
            }
        }
    }
    return CONS32_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
