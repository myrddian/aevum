/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../bench.h"

#include <cons32_scene2.h>
#include <cons32_gfx2.h>

static CoreContext ctx;
static CoreView back;
static SceneId scene;
static bool prepared;
static CoreList list;

/* Stage the same packed atlas and two tilemaps as the raw guest. */
static int32_t load(SceneConfig *cfg)
{
    CoreResource staging, tiles, maps;
    CoreSurface bytes = {0, 32, 8, 32, 8, CORE_VRAM, 0, 0};
    CoreSurface atlas = {0, 64, 8, 32, 4, CORE_INPUT, 0, 0};
    CoreSurface map = {0, 64, 32, 64, 8, CORE_MAP, 0, 0};
    uint32_t done;
    CoreView src;
    CoreFrame frame;
    CoreFence fence;
    OK(core_alloc(ctx, CORE_VRAM, sizeof(art), 0, &staging));
    OK(core_alloc(ctx, CORE_INPUT, sizeof(art.tiles), 0, &tiles));
    OK(core_alloc(ctx, CORE_MAP, sizeof(art.maps), 0, &maps));
    OK(core_upload(ctx, staging, 0, (const uint8_t *)&art, sizeof(art), &done));
    REQUIRE(done == sizeof(art));
    OK(core_view(ctx, tiles, &atlas, &cfg->tiles));
    OK(core_view(ctx, staging, &bytes, &src));
    OK(core_begin(ctx, &frame));
    OK(core_load(&frame, cfg->tiles, src));
    for (uint32_t i = 0; i < 2; i++) {
        map.offset = i * sizeof(art.maps[0]);
        bytes = map;
        bytes.space = CORE_VRAM;
        bytes.offset += sizeof(art.tiles);
        OK(core_view(ctx, maps, &map, &cfg->layers[i].cells));
        OK(core_view(ctx, staging, &bytes, &src));
        OK(core_load(&frame, cfg->layers[i].cells, src));
    }
    OK(core_submit(&frame, &fence));
    OK(core_wait(ctx, fence, CORE_PUBLISHED, 1000));
    OK(core_release(ctx, staging));
    return 0;
}

int32_t bench_open(void)
{
    SceneConfig cfg = {0, 8, 2, BALLS, 0, {{0, 32, 32, 0, CONS32_SCENE_OPAQUE}, {0, 32, 32, 0, 0}}};
    OK(core_open(world.width == 640 ? CORE_640 : CORE_1024, 0, &ctx));
    OK(core_backbuffer(ctx, CORE_RASTER_BACK, &back));
    REQUIRE(!load(&cfg));
    OK(scene_attach(ctx, &cfg, &scene));
    for (uint32_t i = 0; i < BALLS; i++) {
        Cons32SceneSprite sprite = {world.x[i], world.y[i], 4, 2, 2, 0, 0};
        OK(scene_set_sprite(scene, i, &sprite));
    }
    if (prepared) {
        CoreFrame frame;
        OK(core_begin(ctx, &frame));
        OK(scene_render(&frame, back, scene));
        OK(core_compile(&frame, &list));
        OK(core_discard(&frame));
    }
    return 0;
}

int32_t bench_draw(uint32_t moving, uint32_t *fence)
{
    CoreFrame frame;
    if (moving) {
        OK(scene_set_scroll(scene, 0, world.scroll[0], 0));
        OK(scene_set_scroll(scene, 1, world.scroll[1], 0));
        uint32_t xy[BALLS];
        for (uint32_t i = 0; i < moving; i++) {
            xy[i] = CONS32_SCENE_XY(world.x[i], world.y[i]);
        }
        OK(scene_set_positions(scene, 0, xy, moving));
    }
    if (list) {
        OK(core_submit_list(ctx, list, fence));
    } else {
        OK(core_begin(ctx, &frame));
        OK(scene_render(&frame, back, scene));
        OK(core_submit(&frame, fence));
    }
    return 0;
}

int32_t bench_palette(const uint32_t *colors)
{
    return core_palette(ctx, 0, 0, colors, 9);
}

int32_t bench_wait(uint32_t fence, bool publish)
{
    OK(core_wait(ctx, fence, publish ? CORE_PUBLISHED : CORE_STARTED, 1000));
    if (!publish) {
        CoreStatus status;
        OK(core_status(ctx, &status));
        REQUIRE(status.cost == *CONS32_GFX2_FRAME_COST);
    }
    return 0;
}

int32_t bench_close(void)
{
    if (list) {
        OK(core_drop_list(ctx, list));
    }
    OK(scene_detach(scene));
    return core_close(ctx);
}

int main(int argc, char **argv)
{
    int32_t result = 1;
    prepared = argc == 4 && !strcmp(argv[2], "list");
    if (argc == 1) {
        /* Booted directly by the monitor for a bounded device trace. */
        prepared = true;
        result = bench_run(1024, "profile");
        GetChar();
    } else if (argc == 4 && (prepared || !strcmp(argv[2], "core"))) {
        result = bench_run(strcmp(argv[1], "640") == 0 ? 640 : 1024, argv[3]);
    }
    Print("sc result %d\n", result);
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
