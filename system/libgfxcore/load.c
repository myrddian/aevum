/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "transfer.h"

#include "storage.h"

/* LOAD and STORE use byte widths. Keep each view's pitch and permit format
 * reinterpretation only where the two logical rows occupy the same byte count. */
static Cons32DeviceStatus move_rows(CoreFrame *frame, CoreView dst, CoreView src, bool load)
{
    CoreSurface d, s;
    if (!gc_frame(frame) || gc_in_bands() || !gc_view(dst, &d) || !gc_view(src, &s) ||
        ((d.flags & CORE_READ_ONLY) && !(d.flags & CORE_MANAGED)) || (s.flags & CORE_MANAGED) ||
        d.height != s.height ||
        (load ? s.space != CORE_VRAM || d.space == CORE_VRAM
              : s.space == CORE_VRAM || d.space != CORE_VRAM)) {
        return CONS32_DEVICE_INVALID;
    }
    uint32_t width = (s.width * s.bpp + 7u) / 8u;
    if (width != (d.width * d.bpp + 7u) / 8u) {
        return CONS32_DEVICE_INVALID;
    }
    if (!load && gc_state.compact) {
        return CONS32_DEVICE_FAULT_UNAVAILABLE;
    }
    uint32_t reads = gc_transfers(s.offset, s.stride, width, s.height);
    uint32_t writes = gc_transfers(d.offset, d.stride, width, d.height);
    GcTransfer transfer = {0};
    transfer.words[6] = width | (s.height << 16);
    transfer.edges = 33u + 8u * s.height + 2u * (reads + writes);
    transfer.bytes = width * s.height;
    if (d.flags & CORE_MANAGED) {
        transfer.edges = 1;
        transfer.bytes = 0;
    }
    return gc_record_transfer(load ? 0x30u : 0x31u, dst, src, &transfer);
}

Cons32DeviceStatus core_load(CoreFrame *frame, CoreView dst, CoreView src)
{
    return move_rows(frame, dst, src, true);
}

Cons32DeviceStatus core_store(CoreFrame *frame, CoreView dst, CoreView src)
{
    return move_rows(frame, dst, src, false);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
