/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_COPPER_BLITTER_H
#define AEVUM_COPPER_BLITTER_H

#include <stdint.h>

#include <aevum_gfx_values.h>

/* Copper lists and page publication (peripherals v5). */
#define AEVUM_SCENE_COPPER ((__device uint32_t *)0xF005C094)
#define AEVUM_SCENE_COPPER_STATUS ((const __device uint32_t *)0xF005C098)
#define AEVUM_DISPLAY_COPPER ((__device uint32_t *)0xF005C09C)
#define AEVUM_DISPLAY_COPPER_STATUS ((const __device uint32_t *)0xF005C0A0)
#define AEVUM_RASTER_BUFFER_CONTROL ((__device uint32_t *)0xF005C0A4)
#define AEVUM_RASTER_BUFFER_STATUS ((const __device uint32_t *)0xF005C0A8)
#define AEVUM_RASTER_FLIP ((__device uint32_t *)0xF005C0AC)
#define AEVUM_GRAPHICS_RELEASE ((__device uint32_t *)0xF005C0B0)
#define AEVUM_RASTER_FLIPS_640 ((const __device uint32_t *)0xF005C0B4)
#define AEVUM_RASTER_FLIPS_1024 ((const __device uint32_t *)0xF005C0B8)

#define AEVUM_BUFFER_640 1u
#define AEVUM_BUFFER_1024 2u
#define AEVUM_BUFFER_PENDING(bits) ((uint32_t)(bits) << 8)
#define AEVUM_COPPER_ENABLE 1u
#define AEVUM_COPPER_BAD_LIST 0x100u
#define AEVUM_SCENE_COPPER_BANK(bank) ((volatile uint32_t *)(0xF0254000u + 0x2000u * (bank)))
#define AEVUM_DISPLAY_COPPER_BANK(bank) ((volatile uint32_t *)(0xF0258000u + 0x2000u * (bank)))

/* Graphics-memory transfers (peripherals v5). */
#define AEVUM_BLIT_STATUS ((const __device uint32_t *)0xF005C0C0)
#define AEVUM_BLIT_START ((__device uint32_t *)0xF005C0C4)
#define AEVUM_BLIT_EDGES ((const __device uint32_t *)0xF005C0C8)
#define AEVUM_BLIT_REMAINING ((const __device uint32_t *)0xF005C0CC)
#define AEVUM_BLIT_SRC ((__device uint32_t *)0xF005C0D0)
#define AEVUM_BLIT_DST ((__device uint32_t *)0xF005C0D4)
#define AEVUM_BLIT_SRC_XY ((__device uint32_t *)0xF005C0D8)
#define AEVUM_BLIT_DST_XY ((__device uint32_t *)0xF005C0DC)
#define AEVUM_BLIT_SRC_STRIDE ((__device uint32_t *)0xF005C0E0)
#define AEVUM_BLIT_DST_STRIDE ((__device uint32_t *)0xF005C0E4)
#define AEVUM_BLIT_SIZE ((__device uint32_t *)0xF005C0E8)
#define AEVUM_BLIT_COLOR ((__device uint32_t *)0xF005C0EC)
#define AEVUM_BLIT_SCRATCH ((volatile uint8_t *)0xF0260000)

#define AEVUM_BLIT_BUSY 1u
#define AEVUM_BLIT_RESULT(status) (((uint32_t)(status) >> 4) & 15u)
#define AEVUM_BLIT_COPY 1u
#define AEVUM_BLIT_FILL 2u
#define AEVUM_BLIT_COLOR_KEY 3u
#define AEVUM_BLIT_EXPAND 4u
#define AEVUM_BLIT_LINE 5u

/* Blitter v2 and the raster regions (peripherals v11). */
#define AEVUM_BLIT_MODE ((__device uint32_t *)0xF005C100)
#define AEVUM_BLIT_END_XY ((__device uint32_t *)0xF005C104)
#define AEVUM_BLIT_QUEUE ((__device uint32_t *)0xF005C108)
#define AEVUM_BLIT_QUEUE_CONTROL ((__device uint32_t *)0xF005C10C)
#define AEVUM_BLIT_QUEUE_STATUS ((const __device uint32_t *)0xF005C110)
#define AEVUM_REGION(i, j)                                                                        \
    ((__device uint32_t *)(0xF005C200u + 16u * (uint32_t)(i) + 4u * (uint32_t)(j)))

#define AEVUM_BLIT_TRANSPARENT 0x10000u
#define AEVUM_BLIT_BACKGROUND(index) ((uint32_t)(index) << 8)
#define AEVUM_QUEUE_AT_VBLANK 1u
#define AEVUM_QUEUE_RUNNING 1u
#define AEVUM_QUEUE_RESULT(status) (((uint32_t)(status) >> 4) & 15u)
#define AEVUM_QUEUE_COUNT(status) ((uint32_t)(status) >> 16)
#define AEVUM_REGION_COUNT 16u

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
