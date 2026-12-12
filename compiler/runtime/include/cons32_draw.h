/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef CONS32_DRAW_H
#define CONS32_DRAW_H

#include <cons32_gfxcore.h>

#define CONS32_DRAW_VERSION 1u

/* Origins and endpoints are signed 16-bit pixel coordinates. COPY, KEY and EXPAND
 * pair the source rectangle's origin with (x,y) before clipping to both views. */
Cons32DeviceStatus draw_fill(CoreFrame *frame, CoreView dst, CoreRect rect, uint32_t color,
                             uint32_t logic);
Cons32DeviceStatus draw_line(CoreFrame *frame, CoreView dst, int32_t x0, int32_t y0, int32_t x1,
                             int32_t y1, uint32_t color, uint32_t logic);
Cons32DeviceStatus draw_copy(CoreFrame *frame, CoreView dst, int32_t x, int32_t y, CoreView src,
                             CoreRect rect, uint32_t logic);
Cons32DeviceStatus draw_key(CoreFrame *frame, CoreView dst, int32_t x, int32_t y, CoreView src,
                            CoreRect rect, uint32_t key, uint32_t logic);
Cons32DeviceStatus draw_expand(CoreFrame *frame, CoreView dst, int32_t x, int32_t y, CoreView src,
                               CoreRect rect, CoreInk ink);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
