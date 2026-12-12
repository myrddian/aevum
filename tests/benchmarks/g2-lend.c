/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../integration/kernel/libg2/probe.h"

#include <string.h>

/* As in libg2/epoch_hold.c, the lender runs a second copy on the same console.
 * Both use 1024 mode. Rebuild a real lost asset and repaint the whole page on resume.
 * All timestamps are on the same guest clock, including across tasks. */
#define ICONS 8u
static Cons32G2Cmd cmds[ICONS + 1];
static Cons32G2List list;
static uint32_t icon[256];
static uint32_t asset;

static int32_t setup(void)
{
    memset(icon, 0x21, sizeof(icon));
    OK(g2_asset_alloc(sizeof(icon), 0, &asset));
    OK(g2_asset_surface(asset, 32, 32, 32, CONS32_G2_8BPP));
    OK(g2_list_init(&list));
    list.first = cmds;
    cmds[0].op = CONS32_G2_OP_FILL;
    cmds[0].w = 1024;
    cmds[0].h = 768;
    cmds[0].color = 3;
    for (uint32_t i = 0; i < ICONS; i++) {
        Cons32G2Cmd *cmd = &cmds[i + 1];
        cmds[i].next = cmd;
        cmd->op = CONS32_G2_OP_COPY;
        cmd->source = asset;
        cmd->w = 32;
        cmd->h = 32;
        cmd->x = 40u + 70u * i;
        cmd->y = 30u + 50u * (i & 3u);
    }
    return 0;
}

static int32_t draw(void)
{
    uint32_t fence;
    OK(g2_asset_upload(asset, 0, (uint8_t *)icon, sizeof(icon), NULL));
    OK(g2_submit(&list, CONS32_G2_FLIP, &fence));
    OK(g2_frame_wait(fence, CONS32_G2_PUBLISHED, 1000));
    return 0;
}

static int32_t borrower(void)
{
    Cons32G2Frame frame;
    Cons32DeviceStatus status;
    uint32_t start = TimeEdges();
    OK(g2_open(CONS32_G2_1024, 0));
    uint32_t opened = TimeEdges();
    CHECK(setup() == 0);
    CHECK(draw() == 0);
    uint32_t first = TimeEdges();
    do {
        WaitFrame();
        status = g2_frame_status(&frame);
    } while (status == CONS32_DEVICE_OK);
    CHECK(status == CONS32_DEVICE_LOST);
    uint32_t lost = TimeEdges();
    OK(g2_restore());
    uint32_t restored = TimeEdges();
    CHECK(draw() == 0);
    uint32_t done = TimeEdges();
    Print("gb borrow %u %u %u\n", start, opened, first);
    Print("gb redraw %u %u %u %u\n", lost, restored, done, *FRAME_COST);
    return 0;
}

static uint32_t graphics_event(void)
{
    for (;;) {
        int32_t event = GetEvent();
        if (event < 0 || ((uint32_t)event >> 24) == CONS32_EVENT_GRAPHICS) {
            return (uint32_t)event & 255u;
        }
    }
}

static int32_t lender(void)
{
    OK(g2_open(CONS32_G2_1024, 0));
    uint32_t start = TimeEdges();
    CHECK(GraphicsLend(1) == 0);
    int32_t child = TaskRunWith("/BIN/GB", "borrow", TASK_INTERACTIVE, 0);
    CHECK(child > 0 && graphics_event() == 1);
    uint32_t lent = TimeEdges();
    CHECK(graphics_event() == 2);
    uint32_t held = TimeEdges();
    uint32_t cost = *FRAME_COST;
    OK(g2_restore());
    uint32_t resume = TimeEdges();
    CHECK(GraphicsResume(child) == 0);
    uint32_t resumed = TimeEdges();
    Print("gb lend %u %u %u %u\n", start, lent, held, cost);
    Print("gb resume %u %u\n", resume, resumed);
    return 0;
}

int32_t main(int argc, char **argv)
{
    int32_t result = argc > 1 ? borrower() : lender();
    if (argc > 1 || result) {
        Print("gb end %d\n", result);
    }
    for (;;) {
        WaitFrame();
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
