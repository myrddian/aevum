/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../integration/kernel/libg2/probe.h"

#include <string.h>

/* Warm both glyphs, then both copies of this command's place in the atlas. Time
 * g2_submit on its own. After publication FRAME_COST belongs to this fence. */
static uint8_t glyphs[128];
static Cons32G2List list;

static int32_t sample(uint32_t count)
{
    Cons32G2Cmd cmd = {0};
    Cons32G2Frame frame;
    uint32_t fence;

    memset(glyphs, 'A', count);
    cmd.op = CONS32_G2_OP_TEXT;
    cmd.source = (uint32_t)glyphs;
    cmd.sx = count;
    cmd.sy = count;
    cmd.color = 15;
    list.first = &cmd;
    for (uint32_t i = 0; i < 5; i++) {
        glyphs[count / 2] = i == 0 || i == 4 ? 'B' : 'A';
        uint32_t start = TimeEdges();
        OK(g2_submit(&list, CONS32_G2_FLIP, &fence));
        uint32_t edges = TimeEdges() - start;
        OK(g2_frame_wait(fence, CONS32_G2_PUBLISHED, 1000));
        OK(g2_frame_status(&frame));
        if (i >= 3) {
            Print("gb glyphs %u changed %u submit %u frame %u upload %u\n", count, i - 3, edges,
                  frame.cost, frame.text_bytes);
        }
    }
    return 0;
}

static int32_t run(void)
{
    OK(g2_open(CONS32_G2_1024, 0));
    OK(g2_text_atlas(2));
    OK(g2_list_init(&list));
    CHECK(sample(1) == 0);
    CHECK(sample(40) == 0);
    CHECK(sample(128) == 0);
    OK(g2_close());
    return 0;
}

int32_t main(void)
{
    int32_t result = run();
    Print("gb end %d\n", result);
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
