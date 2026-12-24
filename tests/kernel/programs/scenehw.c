/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum_block.h>
#include <aevum_copper_blitter.h>
#include <aevum_gfx.h>
#include <kernel.h>
#include <stddef.h>
#include <stdint.h>

#include "aevum.h"

/* SCENEHW, for the historical lease fixture: a game in a pane through the scene
 * lease (spec/abi/kernel-v6.md#the-scene-lease, spec/abi/libgfx-v2.md#scene-sessions), run from
 * SHELL. Without arguments it is the owner: it opens raster 1, paints a key-coloured area larger
 * than the pane, places the scene in the pane with the origin, the clip and the key, and leases
 * the scene engine to a second SCENEHW, "game", which draws a backdrop and a sprite, submits,
 * checks what its session refuses, finds a SUBMIT that meets the Blitter refused as busy, and
 * traps. The lease comes back, and a third, "again", leases it once more and returns it. The
 * owner then waits for a key, so the test can read the composed frame, which still shows the
 * game's scene inside the pane only. Each step prints one line.
 * With the argument pane it is a game for the GUI's scene pane (tests/integration/gui/pixels.sh):
 * it waits for the GUI's lease, draws the same scene and runs until it is ended. */

#define PANE_X 200
#define PANE_Y 100
#define PANE_W 160u
#define PANE_H 120u
#define OUTSIDE 40u  /* the raster colour around the key area */
#define KEY 41u      /* the key colour, painted over more than the pane */
#define BACKDROP 5u  /* scene palette entries */
#define SPRITE 1u
#define LOWER 6u      /* the backdrop the scene Copper selects from scene line COPPER_LINE */
#define COPPER_LINE 100u
/* An unused scene colour signals the owner on V2, which has no scene Copper selector. */
#define READY 255u
#define SELECTED 0x123456u
#define SPRITE_TILE 1u
#define SPRITE_AT 16

static const char *const self = "/BIN/TST/SCENEHW";

static bool on_v2(void)
{
    AevumGfxCaps caps;

    return gfx_caps(&caps) == AEVUM_DEVICE_OK && caps.driver == AEVUM_GFX_DRIVER_V2;
}

/* Waits up to 2 s for the owner's SceneLease. */
static int32_t leased(void)
{
    for (int32_t polls = 0; polls < 200; polls++) {
        if (SceneLessee() == TaskId()) {
            return 1;
        }
        TaskSleep(10);
    }
    return 0;
}

/* A solid 8 x 8 tile of nibble 1. On V1 exercise MOVER and read tile RAM back. On V2
 * upload through the driver, then check the sprite in the composed frame. */
static int32_t upload_tile(void)
{
    static uint8_t tile[32];
    volatile uint8_t *at = AEVUM_TILE_RAM + 32u * SPRITE_TILE;
    AevumRect r;
    int32_t left;

    for (uint32_t i = 0; i < 32u; i++) {
        tile[i] = 0x11u;
    }
    if (on_v2()) {
        return gfx_tile_upload(SPRITE_TILE, tile, sizeof(tile)) == AEVUM_DEVICE_OK;
    }
    aevum_rect_set(&r, (void *)at, tile, 32u, 32u, 32u, 1u);
    left = aevum_copy_rect(&r);
    return left == 0 && at[0] == 0x11u && at[31] == 0x11u;
}

static AevumDeviceStatus sprite(void)
{
    AevumGfxSprite s = {0};

    s.x = SPRITE_AT;
    s.y = SPRITE_AT;
    s.tile = SPRITE_TILE;
    s.width = 1;
    s.height = 1;
    s.flags = AEVUM_GFX_SPRITE_ENABLE;
    return gfx_scene_sprite(0, &s);
}

/* Submits the scene and waits for it to publish. SUBMIT is refused while the Blitter runs, which
 * the graphics owner may start at any time, so a lessee tries again for up to 2 s. */
static int32_t publish(void)
{
    uint32_t fence = 0;
    AevumDeviceStatus status = gfx_scene_submit(&fence);

    for (int32_t polls = 0; polls < 200 && status == AEVUM_DEVICE_BUSY; polls++) {
        TaskSleep(10);
        status = gfx_scene_submit(&fence);
    }
    if (status != AEVUM_DEVICE_OK || gfx_scene_wait(fence) != AEVUM_DEVICE_OK) {
        return 0;
    }
    AevumGfxFrame frame;
    return gfx_scene_poll(fence) == AEVUM_DEVICE_OK && gfx_frame_status(&frame) == AEVUM_DEVICE_OK &&
           frame.sprites_drawn == 1u;
}

/* The scene: twice the pane's size, so only the clip keeps it inside the pane. */
static int32_t draw_scene(void)
{
    AevumGfxBackground off = {0};
    int32_t ok;

    ok = gfx_scene_size(2u * PANE_W, 2u * PANE_H, BACKDROP) == AEVUM_DEVICE_OK &&
         gfx_scene_palette_set(BACKDROP, 0x00FF00u) == AEVUM_DEVICE_OK &&
         gfx_scene_palette_set(SPRITE, 0xFF0000u) == AEVUM_DEVICE_OK &&
         gfx_scene_background(0, &off) == AEVUM_DEVICE_OK &&
         gfx_scene_background(1, &off) == AEVUM_DEVICE_OK &&
         gfx_sprites_disable(1, 127) == AEVUM_DEVICE_OK && sprite() == AEVUM_DEVICE_OK;
    return ok && publish();
}

/* Waits up to 3 s for RASTER to read raster. */
static int32_t raster_reads(uint32_t raster)
{
    for (int32_t polls = 0; polls < 300; polls++) {
        if (*AEVUM_VIDEO_RASTER == raster) {
            return 1;
        }
        TaskSleep(10);
    }
    return 0;
}

/* The scene Copper, the lessee's: from COPPER_LINE down the backdrop is LOWER. The owner closes
 * and reopens its session meanwhile, whose GRAPHICS_RELEASE clears both Copper selects; the
 * scene select must still be the lessee's afterwards (fix round 1), and a second SUBMIT shows
 * the lower backdrop. Returns whether the select was kept and the scene published. */
static int32_t copper_kept(void)
{
    uint32_t select;

    if (gfx_scene_palette_set(LOWER, 0x0000FFu) != AEVUM_DEVICE_OK ||
        gfx_copper_begin(AEVUM_GFX_COPPER_SCENE) != AEVUM_DEVICE_OK ||
        gfx_copper_move(COPPER_LINE, AEVUM_COPPER_BACKDROP, LOWER) != AEVUM_DEVICE_OK ||
        gfx_copper_commit(NULL) != AEVUM_DEVICE_OK) {
        return 0;
    }
    if (on_v2()) {
        if (gfx_scene_palette_set(READY, SELECTED) != AEVUM_DEVICE_OK) {
            return 0;
        }
        for (uint32_t i = 0; i < 180u; i++) {
            if (AEVUM_PALETTE[READY] == SELECTED) {
                return publish();
            }
            WaitFrame();
        }
        return 0;
    }
    select = *AEVUM_SCENE_COPPER;
    if (select == 0 || !raster_reads(0) || !raster_reads(1)) {
        return 0;
    }
    TaskSleep(50); /* the owner's open and composition */
    return *AEVUM_SCENE_COPPER == select && publish();
}

/* SUBMIT meets the Blitter, which may run an owner's fill at any time: a fill of 256 KiB of
 * graphics scratch, which nothing here uses, started through the registers, runs while the lessee
 * submits. The hardware refuses that SUBMIT, so LIBGFX must report AEVUM_DEVICE_BUSY and give no
 * fence, and a SUBMIT after the fill is accepted. Returns whether both held. */
static int32_t submit_meets_blitter(void)
{
    uint32_t fence = 0;
    AevumDeviceStatus refused;

    *AEVUM_BLIT_DST = (uint32_t)AEVUM_BLIT_SCRATCH;
    *AEVUM_BLIT_DST_XY = 0;
    *AEVUM_BLIT_DST_STRIDE = 1024u;
    *AEVUM_BLIT_SIZE = AEVUM_PACK_XY(1024, 256);
    *AEVUM_BLIT_COLOR = 0;
    *AEVUM_BLIT_MODE = 0;
    *AEVUM_BLIT_START = AEVUM_BLIT_FILL;
    refused = gfx_scene_submit(&fence);
    if (refused != AEVUM_DEVICE_BUSY || fence != 0 ||
        (*AEVUM_BLIT_STATUS & AEVUM_BLIT_BUSY) == 0) {
        return 0;
    }
    while ((*AEVUM_BLIT_STATUS & AEVUM_BLIT_BUSY) != 0) {
        TaskYield();
    }
    return gfx_scene_submit(&fence) == AEVUM_DEVICE_OK && gfx_scene_wait(fence) == AEVUM_DEVICE_OK;
}

/* The lessee: the owner's calls are not its own, the Blitter stays with the owner, and the
 * scene is its. It ends by trapping, Review Focus 7. */
static int32_t game(void)
{
    AevumGfxBlit blit = {AEVUM_GFX_RASTER, AEVUM_GFX_RASTER, 0, 0, 8, 8, 4, 4, 0};
    AevumGfxComposition place = {1, 0, 0, {0, 0, 16, 16}, 0};
    int32_t not_owner, opened, blitted, placed, met, moved, drawn, kept;

    if (!leased()) {
        aevum_print("SCENEHW game no lease\n");
        return 2;
    }
    not_owner = SceneLease(TaskId());
    opened = gfx_open(AEVUM_GFX_DEFAULT, 0);
    if (opened != AEVUM_DEVICE_OK) {
        return 2;
    }
    blitted = gfx_blit(&blit);
    placed = gfx_scene_compose(&place);
    met = on_v2() ? 0 : submit_meets_blitter();
    moved = upload_tile();
    drawn = draw_scene();
    kept = copper_kept();
    if (on_v2()) {
        aevum_print("SCENEHW V2 lease %d open %d blit %d compose %d upload %d scene %d copper %d\n",
                     not_owner, opened, blitted == AEVUM_GFX_REFUSED, placed == AEVUM_GFX_REFUSED,
                     moved, drawn, kept);
    } else {
        aevum_print("SCENEHW game lease %d open %d blit %d compose %d mover %d scene %d copper %d\n",
                     not_owner, opened, blitted == AEVUM_GFX_REFUSED,
                     placed == AEVUM_GFX_REFUSED, moved, drawn, kept);
        aevum_print("SCENEHW game busy blitter %d\n", met);
    }
    return *(volatile int32_t *)0x01000000;
}

/* The second lessee: opens a session on the returned scene and gives the lease back, after
 * which its session's scene calls find the lease gone. */
static int32_t again(void)
{
    int32_t opened, returned, lost;

    if (!leased()) {
        return 2;
    }
    opened = gfx_open(AEVUM_GFX_DEFAULT, 0);
    returned = SceneReturn();
    lost = gfx_scene_size(16, 16, 0) == AEVUM_DEVICE_CONFLICT;
    aevum_print("SCENEHW again open %d return %d lessee %d lost %d\n", opened, returned,
                 SceneLessee(), lost);
    gfx_close();
    return 0;
}

/* Raster 1: the outside colour, the key over more than the pane, the scene placed in the pane. */
static int32_t place_pane(void)
{
    AevumGfxComposition place = {1, PANE_X, PANE_Y, {PANE_X, PANE_Y, PANE_W, PANE_H}, KEY};

    return gfx_open(AEVUM_GFX_DIRECT_1024, 0) == AEVUM_DEVICE_OK &&
           gfx_palette_set(OUTSIDE, 0x102030u) == AEVUM_DEVICE_OK &&
           gfx_palette_set(KEY, 0x405060u) == AEVUM_DEVICE_OK &&
           gfx_fill(0, 0, 1024, 768, OUTSIDE) == AEVUM_DEVICE_OK &&
           gfx_fill(PANE_X, PANE_Y, 2u * PANE_W, 2u * PANE_H, KEY) == AEVUM_DEVICE_OK &&
           gfx_scene_compose(&place) == AEVUM_DEVICE_OK &&
           (!on_v2() || gfx_present(NULL) == AEVUM_DEVICE_OK);
}

/* Once the game has selected its scene Copper, the owner closes its own session and opens it
 * again, as a GUI may, with the lease held throughout. */
static void reopen(void)
{
    bool v2 = on_v2();
    for (int32_t polls = 0; polls < 300; polls++) {
        if (v2 ? AEVUM_SCENE_PALETTE[READY] == SELECTED : *AEVUM_SCENE_COPPER != 0) {
            break;
        }
        TaskSleep(10);
    }
    gfx_close();
    if (place_pane() && v2) {
        gfx_palette_set(READY, SELECTED);
    }
}

/* Runs SCENEHW mode, leases it the scene and waits for its end, reopening the owner's session
 * meanwhile for the game. While it is leased the owner's own scene calls are refused: refused is
 * whether they were. */
static int32_t lease_to(const char *mode, int32_t *lease, int32_t *refused)
{
    int32_t child = TaskRunWith(self, mode, TASK_INTERACTIVE, 0);

    *lease = SceneLease(child);
    *refused = gfx_scene_size(16, 16, 0) == AEVUM_GFX_REFUSED;
    if (mode[0] == 'g') {
        reopen();
    }
    return TaskWait(child);
}

static int32_t owner(void)
{
    uint32_t rgb = 0;
    int32_t placed, lease, refused, code, again_lease, again_code, mine;

    placed = place_pane();
    if (on_v2()) {
        gfx_scene_palette_set(READY, 0);
        gfx_palette_set(READY, 0);
    }
    aevum_print("SCENEHW owner %d\n", placed);
    code = lease_to("game", &lease, &refused);
    aevum_print("SCENEHW trapped %d lease %d refused %d lessee %d\n", code, lease, refused,
                 SceneLessee());
    again_code = lease_to("again", &again_lease, &refused);
    aevum_print("SCENEHW again %d lease %d\n", again_code, again_lease);
    mine = gfx_scene_palette_get(BACKDROP, &rgb) == AEVUM_DEVICE_OK && rgb == 0x00FF00u;
    aevum_print("SCENEHW scene back %d\n", mine);
    aevum_print("SCENEHW waiting\n");
    GetChar();
    gfx_close();
    return 0;
}

/* A game in a GUI scene pane: the GUI leases it the scene and places the scene in the pane. It
 * draws the scene once and then waits frame after frame until the GUI's close ends it. The second
 * SUBMIT finds the first one's frame unpublished, and that refusal must not end a protected task. */
static int32_t pane(void)
{
    int32_t opened;
    int32_t moved;
    int32_t drawn;

    if (!leased()) {
        aevum_print("SCENEHW pane no lease\n");
        return 2;
    }
    opened = gfx_open(AEVUM_GFX_DEFAULT, 0);
    moved = upload_tile();
    drawn = draw_scene();
    *AEVUM_VIDEO_SUBMIT = 1;
    *AEVUM_VIDEO_SUBMIT = 1;
    aevum_print("SCENEHW pane open %d mover %d scene %d\n", opened, moved, drawn);
    for (;;) {
        gfx_wait_frame(NULL);
    }
}

int main(int argc, char **argv)
{
    if (argc > 1 && argv[1][0] == 'p') {
        return pane();
    }
    if (argc > 1 && argv[1][0] == 'g') {
        return game();
    }
    if (argc > 1 && argv[1][0] == 'a') {
        return again();
    }
    return owner();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
