/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef GC_TRANSFER_H
#define GC_TRANSFER_H

#include "core_internal.h"

/* Indexed rectangles share CORE's joint clip and overlap rules with text masks. */
#define GC_COPY 0x33u
#define GC_KEY 0x34u
#define GC_FILL 0x35u
#define GC_EXPAND 0x36u

typedef struct {
    CoreView dst, src;
    int32_t x, y;
    CoreRect rect;
    uint32_t op, color, mode;
} GcRectangle;

typedef struct {
    uint32_t words[10];
    uint32_t edges, bytes;
} GcTransfer;

Cons32DeviceStatus gc_record_transfer(uint32_t op, CoreView dst, CoreView src, GcTransfer *t);
uint32_t gc_transfers(uint32_t offset, uint32_t stride, uint32_t width, uint32_t height);
Cons32DeviceStatus gc_rectangle(CoreFrame *frame, const GcRectangle *r);
Cons32DeviceStatus gc_expand(CoreFrame *frame, CoreView dst, int32_t x, int32_t y, CoreView src,
                             CoreRect rect, CoreInk ink);
Cons32DeviceStatus gc_line(CoreView dst, uint32_t start, uint32_t end, uint32_t color,
                           uint32_t logic, uint32_t steps, uint32_t drawn);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
