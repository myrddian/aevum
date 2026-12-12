/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../integration/kernel/libg2/probe.h"

/* One transfer per raw list. Strides match videobench --transfers. Slot 1 is the
 * raster back page, 7 the scene back page. No CPU or guest memory reads of VRAM. */
#define LOAD 0x30u
#define KEY 0x34u
#define LINE 0x37u
#define SIZE(w, h) ((w) | ((h) << 16))

static int32_t prepare(void)
{
    uint32_t pixels[16] = {0x800000, SIZE(320, 240), 320, 0x80000003};
    uint32_t bits[16] = {0x820000, SIZE(320, 240), 40, 0x80000000};
    uint32_t input[16] = {0, SIZE(320, 240), 320, 0x80000013};

    OK(g2_open(CONS32_G2_1024, 0));
    OK(g2_raw_begin());
    OK(g2_raw_slot(3, pixels));
    OK(g2_raw_slot(4, bits));
    OK(g2_raw_slot(5, input));
    input[0] = 0x20000;
    OK(g2_raw_slot(6, input));
    return 0;
}

/* Hold the published set steady for gfx_timeline until the host sends the next key. */
static int32_t publish(uint32_t flags, uint32_t w, uint32_t h)
{
    uint32_t fence;
    OK(g2_raw_commit(flags, &fence));
    OK(g2_frame_wait(fence, CONS32_G2_PUBLISHED, 1000));
    Print("gb frame %u %u %u %u\n", fence, w, h, *FRAME_COST);
    GetChar();
    return 0;
}

static int32_t transfer(uint32_t op, uint32_t w, uint32_t h)
{
    /* Slots for LOAD, STORE, MOVE, COPY, KEY, FILL, EXPAND and LINE in opcode order. */
    static const uint32_t sources[] = {3, 5, 5, 3, 3, 0, 4, 0};
    static const uint32_t targets[] = {5, 1, 6, 1, 1, 1, 1, 1};
    uint32_t words[2] = {op << 24 | 32u, 0};
    uint32_t slot[16] = {0};
    slot[0] = sources[op - LOAD];
    slot[1] = targets[op - LOAD];
    if (op == LINE) {
        slot[9] = SIZE(w - 1u, h - 1u);
    } else {
        slot[6] = SIZE(w, h);
    }
    if (op >= KEY) {
        slot[7] = 7;
    }
    OK(g2_raw_slot(32, slot));
    OK(g2_raw_words(0, words, 2));
    return publish(slot[1] == 1 ? CONS32_G2_RAW_FLIP_RASTER : 0, w, h);
}

/* Timeline list E from gfx2_timeline_test.h, on the scene back page. The program
 * is LDI R0,7 / OUT R0. Only band height varies, with 640 x 480 pixels each time. */
static int32_t bands(uint32_t rows)
{
    uint32_t scene[16] = {0, SIZE(640, 480), 640, 0x80002003};
    uint32_t program[16] = {0, 0x4C080007, 0, 0x5C000000};
    uint32_t list[] = {0x11000120, 0x22010007, rows, 0x20020000, 0, SIZE(640, 480), 0x23000000, 0};
    OK(g2_raw_slot(7, scene));
    OK(g2_raw_slot(32, program));
    OK(g2_raw_words(0, list, 8));
    return publish(CONS32_G2_RAW_FLIP_SCENE, 640, rows);
}

int32_t main(void)
{
    static const uint32_t widths[] = {16, 64, 320};
    static const uint32_t heights[] = {16, 64, 240};
    int32_t result = prepare();
    for (uint32_t i = 0; !result && i < 3; i++) {
        for (uint32_t op = LOAD; !result && op <= LINE; op++) {
            result = transfer(op, widths[i], heights[i]);
        }
    }
    for (uint32_t rows = 16; !result && rows <= 48; rows += 32) {
        result = bands(rows);
    }
    Print("gb end %d\n", result);
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
