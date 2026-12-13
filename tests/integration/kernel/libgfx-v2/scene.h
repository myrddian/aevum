/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_TEST_LIBGFX_V2_SCENE_H
#define CONS32_TEST_LIBGFX_V2_SCENE_H

#include <cons32.h>
#include <cons32_gfx.h>
#include <cons32_gfx2.h>
#include <kernel.h>

/* The scene probe uses LIBGFX's public calls alone and is linked with /SYS/LIB/LIBGFX.O's own
 * object. What only the V2 device has is read at addresses written out here. */

#define OK(call) CHECK((call) == CONS32_DEVICE_OK)
#define CHECK(value) do { if (!(value)) return __LINE__; } while (0)
/* A part of a test, which reports the line where it stopped. */
#define PART(call) do { int32_t line_ = (call); if (line_ != 0) return line_; } while (0)

#define V2_REGISTER(offset) ((const __device uint32_t *)(0xF005C000u + (offset)))
#define COMMIT_SEQ V2_REGISTER(0x310u)
#define FRAME_STARTED V2_REGISTER(0x320u)
#define FRAME_COST V2_REGISTER(0x328u)
#define COMMIT_REFUSALS V2_REGISTER(0x330u)
#define UPLOAD_DEST V2_REGISTER(0x340u)

/* Inspect the submitted planner hints directly. A cache hit can make a
 * large range free. Account for the one band loop in a scene part. */
static inline uint32_t scene_hint_bytes(void)
{
    uint32_t bytes = 0, repeat = 1;
    for (uint32_t i = 513; i < 1023;) {
        uint32_t header = CONS32_GFX2_LIST[i];
        uint32_t op = header >> 24;
        if (op <= 1u) {
            break;
        }
        if (op == 0x22u) {
            uint32_t height = CONS32_GFX2_SLOT(header & 255u)[1] >> 16;
            uint32_t rows = CONS32_GFX2_LIST[i + 1u];
            repeat = (height + rows - 1u) / rows;
        } else if (op == 0x23u) {
            repeat = 1;
        } else if (op == 0x30u) {
            uint32_t size = CONS32_GFX2_SLOT(header & 255u)[6];
            bytes += (size >> 16) * (size & 65535u) * repeat;
        }
        i += 1u + ((header >> 16) & 255u);
    }
    return bytes;
}

/* scene.c: a submit and the wait for its publication. scene_v2.c: the V2 driver's own tests. */
int32_t scene_shown(void);
int32_t scene_v2(void);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
