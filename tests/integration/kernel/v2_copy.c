/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <cons32_g2.h>
#include <cons32_gfx.h>
#include <kernel.h>
#include <string.h>

#define OK(call) do { if ((call) != CONS32_DEVICE_OK) return __LINE__; } while (0)

static uint8_t art[640 * 384];

static void inspect(void)
{
    while (EventAvail()) {
        GetEvent();
    }
    while (!EventAvail()) {
        TaskSleep(2);
    }
}

static int immediate(void)
{
    uint32_t bitmap;
    OK(gfx_open(CONS32_GFX_BUFFERED_640, 0));
    OK(gfx_bitmap_alloc(640, 384, &bitmap));
    OK(gfx_bitmap_upload(bitmap, art, sizeof(art), 640));
    Cons32GfxBlit b = {bitmap, 0, 0, 0, 0, 0, 640, 384, 0};
    OK(gfx_blit(&b));
    OK(gfx_present(NULL));
    inspect();
    Cons32GfxBlit keyed = {bitmap, 0, 2, 1, -3, 7, 74, 73, 0};
    OK(gfx_fill(0, 0, 640, 480, 21));
    OK(gfx_fill(-3, 7, 74, 73, 42));
    OK(gfx_blit_key(&keyed));
    keyed.destination_x = 81;
    OK(gfx_blit_key(&keyed));
    OK(gfx_present(NULL));
    inspect();
    OK(gfx_fill(0, 0, 640, 480, 21));
    Cons32GfxBlit tile = {bitmap, 0, 0, 0, 0, 0, 64, 64, 0};
    for (int i = 0; i < 10; i++) {
        tile.destination_x = i * 64;
        if (i == 0) {
            OK(gfx_blit_mode(CONS32_GFX_XOR));
        } else if (i == 1) {
            OK(gfx_blit_mode(CONS32_GFX_REPLACE));
        }
        OK(gfx_blit(&tile));
    }
    OK(gfx_present(NULL));
    inspect();
    OK(gfx_close());
    return 0;
}

static int tiles(uint32_t bitmap)
{
    uint32_t fence;
    Cons32G2Cmd cmds[11] = {0};
    cmds[0].op = CONS32_G2_OP_FILL;
    cmds[0].color = 21;
    cmds[0].w = 640;
    cmds[0].h = 480;
    for (int i = 0; i < 10; i++) {
        Cons32G2Cmd *tile = &cmds[i + 1];
        cmds[i].next = tile;
        tile->source = bitmap;
        tile->op = CONS32_G2_OP_COPY;
        tile->mode = i == 0 ? CONS32_GFX_XOR : 0;
        tile->w = 64;
        tile->h = 64;
        tile->x = i * 64;
    }
    Cons32G2List list = {0};
    list.first = cmds;
    OK(g2_submit(&list, CONS32_G2_FLIP | CONS32_G2_WAIT, &fence));
    inspect();
    return 0;
}

static int listed(void)
{
    uint32_t bitmap, done, fence;
    OK(g2_open(CONS32_G2_640, 0));
    OK(g2_asset_alloc(sizeof(art), 0, &bitmap));
    OK(g2_asset_surface(bitmap, 640, 384, 640, CONS32_G2_8BPP));
    OK(g2_asset_upload(bitmap, 0, art, sizeof(art), &done));
    Cons32G2Cmd copy = {0};
    copy.op = CONS32_G2_OP_COPY;
    copy.source = bitmap;
    copy.w = 640;
    copy.h = 384;
    Cons32G2List list = {0};
    list.first = &copy;
    OK(g2_submit(&list, CONS32_G2_FLIP | CONS32_G2_WAIT, &fence));
    inspect();
    Cons32G2Cmd clear = {0};
    clear.op = CONS32_G2_OP_FILL;
    clear.w = 640;
    clear.h = 480;
    clear.color = 21;
    Cons32G2Cmd fill = {0};
    fill.op = CONS32_G2_OP_FILL;
    fill.x = -3;
    fill.y = 7;
    fill.w = 74;
    fill.h = 73;
    fill.color = 42;
    Cons32G2Cmd key = fill;
    key.op = CONS32_G2_OP_KEY;
    key.source = bitmap;
    key.color = 0;
    key.sx = 2;
    key.sy = 1;
    Cons32G2Cmd mask = key;
    mask.x = 81;
    clear.next = &fill;
    fill.next = &key;
    key.next = &mask;
    Cons32G2List clipped = {0};
    clipped.first = &clear;
    for (int i = 0; i < 2; i++) {
        OK(g2_submit(&clipped, CONS32_G2_FLIP | CONS32_G2_WAIT, &fence));
        inspect();
    }
    OK(tiles(bitmap));
    OK(g2_close());
    return 0;
}

/* Read a bitmap immediately after an overlapping move. The move must
 * preserve the source, and the PP must see the updated bitmap. */
static int wide(void)
{
    uint32_t bitmap;
    OK(gfx_open(CONS32_GFX_BUFFERED_1024, 0));
    OK(gfx_bitmap_alloc(640, 384, &bitmap));
    OK(gfx_bitmap_upload(bitmap, art, sizeof(art), 640));
    Cons32GfxBlit move = {bitmap, bitmap, 0, 0, 3, 0, 64, 64, 0};
    OK(gfx_blit(&move));
    Cons32GfxBlit blit = {bitmap, 0, 3, 0, 960, 704, 64, 64, 0};
    OK(gfx_blit(&blit));
    OK(gfx_raster_copy(769, 513, art + 1, 640, 65, 64));
    OK(gfx_present(NULL));
    inspect();
    OK(gfx_close());
    return 0;
}

static int direct(void)
{
    OK(gfx_open(CONS32_GFX_DIRECT_640, 0));
    OK(gfx_fill(0, 0, 640, 480, 88));
    OK(gfx_present(NULL));
    inspect();
    OK(gfx_close());
    return 0;
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "direct") == 0) {
        return direct();
    }
    if (argc > 1 && strcmp(argv[1], "reject") == 0) {
        if (gfx_open(CONS32_GFX_BUFFERED_640, 0) != CONS32_DEVICE_FAULT_UNAVAILABLE ||
            g2_open(CONS32_G2_640, 0) != CONS32_DEVICE_FAULT_UNAVAILABLE) {
            return 1;
        }
        Print("V2 required\n");
        return 0;
    }
    for (int i = 0; i < 640; i++) {
        art[i] = i % 7;
    }
    for (int y = 1; y < 384; y++) {
        memcpy(art + y * 640, art, 640);
        art[y * 640 + 1] = y % 250 + 1;
    }
    if (argc > 1 && strcmp(argv[1], "wide") == 0) {
        return wide();
    }
    int result = argc > 1 ? listed() : immediate();
    Print("copy %d\n", result);
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
