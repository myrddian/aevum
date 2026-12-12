/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32_draw.h>
#include <cons32_gfx2.h>
#include <cons32_scene2.h>
#include <stddef.h>
#include <string.h>

#define CHECK(test)                                                                                \
    do {                                                                                           \
        if (!(test)) {                                                                             \
            return __LINE__;                                                                       \
        }                                                                                          \
    } while (0)
#define OK(call) CHECK((call) == CONS32_DEVICE_OK)
#define INVALID(call) CHECK((call) == CONS32_DEVICE_INVALID)
#define BUSY(call) CHECK((call) == CONS32_DEVICE_BUSY)
#define RUN(call)                                                                                  \
    do {                                                                                           \
        int result = (call);                                                                       \
        if (result) {                                                                              \
            return result;                                                                         \
        }                                                                                          \
    } while (0)

typedef struct {
    CoreContext ctx;
    CoreResource input, map, vram;
    CoreView tiles, cells, target;
    SceneId world;
} Fixture;

static int publish(CoreContext ctx, CoreFrame *frame)
{
    CoreFence fence;
    OK(core_submit(frame, &fence));
    OK(core_wait(ctx, fence, CORE_PUBLISHED, 1000));
    return 0;
}

/* Tile 0 alternates indices 0 and 1. Both worlds reference the same resident bytes. */
static int setup(Fixture *f)
{
    static uint8_t bytes[2080];
    CoreSurface atlas = {0, 64, 1, 32, 4, CORE_INPUT, 0, 0};
    CoreSurface map = {0, 64, 32, 64, 8, CORE_MAP, 0, 0};
    CoreSurface src = {0, 32, 1, 32, 8, CORE_VRAM, 0, 0};
    CoreSurface cells = {32, 64, 32, 64, 8, CORE_VRAM, 0, 0};
    CoreSurface target = {2080, 16, 8, 16, 8, CORE_VRAM, 0, 0};
    CoreView art, entries;
    CoreContext ctx = f->ctx;
    CoreFrame frame;
    uint32_t done;
    memset(bytes, 0x10, 32);
    OK(core_alloc(ctx, CORE_INPUT, 32, 0, &f->input));
    OK(core_alloc(ctx, CORE_MAP, 2048, 0, &f->map));
    OK(core_alloc(ctx, CORE_VRAM, 2208, 0, &f->vram));
    OK(core_view(ctx, f->input, &atlas, &f->tiles));
    OK(core_view(ctx, f->map, &map, &f->cells));
    OK(core_view(ctx, f->vram, &src, &art));
    OK(core_view(ctx, f->vram, &cells, &entries));
    OK(core_view(ctx, f->vram, &target, &f->target));
    OK(core_upload(ctx, f->vram, 0, bytes, sizeof(bytes), &done));
    CHECK(done == sizeof(bytes));
    OK(core_begin(ctx, &frame));
    OK(core_load(&frame, f->tiles, art));
    OK(core_load(&frame, f->cells, entries));
    return publish(ctx, &frame);
}

static int edits(Fixture *f)
{
    SceneConfig config = {0};
    SceneId id = 999;
    Cons32SceneSprite sprite = {-1, 0, 0, 1, 1, 4, CONS32_SCENE_FLIP_X | CONS32_SCENE_FLIP_Y};
    uint32_t xy[2] = {CONS32_SCENE_XY(-32768, 32767), CONS32_SCENE_XY(4, 0)};
    config.tiles = f->tiles;
    config.tile_count = 1;
    config.layer_count = 1;
    config.sprite_count = 128;
    config.layers[0].cells = f->cells;
    config.layers[0].width = 32;
    config.layers[0].height = 32;
    config.layers[0].flags = CONS32_SCENE_OPAQUE;
    config.layers[0].block = 1;
    INVALID(scene_attach(f->ctx, &config, &id));
    CHECK(id == 999);
    config.layers[0].block = 0;
    OK(scene_attach(f->ctx, &config, &id));
    OK(scene_set_sprite(id, 127, &sprite));
    INVALID(scene_set_sprite(id, 128, &sprite));
    sprite.tile = 1;
    INVALID(scene_set_sprite(id, 127, &sprite));
    OK(scene_set_positions(id, 126, xy, 2));
    INVALID(scene_set_positions(id, 127, xy, 2));
    INVALID(scene_set_positions(id, 0, NULL, 1));
    OK(scene_set_positions(id, 128, NULL, 0));
    INVALID(scene_set_position(id, 127, 32768, 0));
    OK(scene_set_scroll(id, 0, INT32_MIN, -1));
    INVALID(scene_set_scroll(id, 1, 0, 0));
    INVALID(scene_rebind(id, f->cells, &f->cells, 1));
    OK(scene_rebind(id, f->tiles, &f->cells, 1));
    f->world = id;
    return 0;
}

static int drafts(Fixture *f)
{
    SceneConfig config = {0};
    SceneId other;
    CoreFrame frame;
    config.tiles = f->tiles;
    config.tile_count = 1;
    config.backdrop = 7;
    OK(scene_attach(f->ctx, &config, &other));
    OK(scene_rebind(other, f->tiles, NULL, 0));
    OK(core_begin(f->ctx, &frame));
    INVALID(scene_render(&frame, f->tiles, f->world));
    OK(scene_begin_bands(&frame, f->target, f->world));
    INVALID(scene_render(&frame, f->target, other));
    BUSY(scene_set_sprite(f->world, 0, NULL));
    BUSY(scene_set_position(f->world, 127, 2, 0));
    BUSY(scene_rebind(f->world, f->tiles, &f->cells, 1));
    BUSY(scene_detach(f->world));
    OK(core_end_bands(&frame));
    OK(scene_render(&frame, f->target, other));
    /* A second 128-slot contribution cannot fit. The previous draft must survive. */
    CHECK(scene_render(&frame, f->target, f->world) == CONS32_DEVICE_NO_SPACE);
    OK(core_discard(&frame));
    OK(scene_detach(other));
    INVALID(scene_detach(other));
    OK(scene_set_position(f->world, 127, 1, 0));
    return 0;
}

static int custom(Fixture *f)
{
    static const uint32_t keyed[] = {0x20020000, 0x40080000, 0, 0x5c000000};
    CoreContext ctx = f->ctx;
    CoreFrame frame;
    CoreBinding effect;
    CoreProgram program;
    OK(core_program(ctx, CORE_PP_V1, keyed, 2, &program));
    OK(core_bind(ctx, program, &effect));
    OK(core_bind_rows(ctx, effect, f->tiles, 15, 2));
    INVALID(scene_layer_program(f->world, 0, effect));
    OK(core_bind_rows(ctx, effect, 0, 0, 0));
    OK(scene_layer_program(f->world, 0, effect));
    BUSY(core_drop_binding(ctx, effect));
    OK(core_begin(ctx, &frame));
    OK(scene_render(&frame, f->target, f->world));
    CoreList list = 91;
    INVALID(core_compile(&frame, &list));
    CHECK(list == 91);
    BUSY(scene_layer_program(f->world, 0, 0));
    RUN(publish(ctx, &frame));
    OK(core_bind_surface(ctx, effect, 0, f->tiles));
    INVALID(scene_sprite_program(f->world, effect));
    OK(core_begin(ctx, &frame));
    INVALID(scene_render(&frame, f->target, f->world));
    OK(scene_layer_program(f->world, 0, 0));
    OK(core_drop_binding(ctx, effect));
    OK(core_drop_program(ctx, program));
    OK(scene_render(&frame, f->target, f->world));
    return publish(ctx, &frame);
}

/* Keep one sparse update through discard and a repeated move, then switch
 * geometry and replay. A 2-pair sprite covering 3 groups rather than 1 for
 * eight rows changes the device estimate by exactly eight edges. */
static int cached(Fixture *f, uint32_t full_cost)
{
    CoreFrame frame;
    CoreStatus status;
    CoreContext ctx = f->ctx;
    CoreView half;
    CoreRect bounds = {0, 0, 8, 8};
    OK(core_subview(ctx, f->target, bounds, &half));
    OK(scene_set_position(f->world, 127, 14, 0));
    OK(core_begin(ctx, &frame));
    OK(scene_render(&frame, half, f->world));
    OK(core_discard(&frame));
    OK(scene_set_position(f->world, 127, 14, 0));
    OK(core_begin(ctx, &frame));
    OK(scene_render(&frame, f->target, f->world));
    RUN(publish(ctx, &frame));
    OK(core_status(ctx, &status));
    CHECK(status.cost + 8 == full_cost);
    CHECK(!status.list_words && status.descriptor_words == 1);
    OK(core_begin(ctx, &frame));
    OK(scene_render(&frame, f->target, f->world));
    RUN(publish(ctx, &frame));
    OK(core_status(ctx, &status));
    CHECK(status.cost + 8 == full_cost);
    CHECK(!status.list_words && !status.descriptor_words);
    OK(core_drop_view(ctx, half));
    return 0;
}

/* The same batch occupies two different ranges. Both copies need the edit
 * even when the first view clips the sprite away. */
static int repeated(Fixture *f)
{
    CoreContext ctx = f->ctx;
    SceneConfig config = {0};
    CoreView half;
    CoreRect bounds = {0, 0, 8, 8};
    Cons32SceneSprite sprite = {8, 0, 0, 1, 1, 0, 0};
    SceneId id;
    config.tiles = f->tiles;
    config.tile_count = 1;
    config.sprite_count = 16;
    OK(scene_attach(ctx, &config, &id));
    OK(scene_set_sprite(id, 15, &sprite));
    OK(core_subview(ctx, f->target, bounds, &half));
    for (uint32_t i = 0; i < 3; i++) {
        CoreFrame frame;
        CoreStatus status;
        OK(scene_set_position(id, 15, i == 0 ? 8 : 9, 0));
        OK(core_begin(ctx, &frame));
        OK(scene_render(&frame, half, id));
        OK(scene_render(&frame, f->target, id));
        RUN(publish(ctx, &frame));
        OK(core_status(ctx, &status));
        if (i) {
            CHECK(!status.list_words && status.descriptor_words == (i == 1 ? 2u : 0u));
        }
    }
    OK(core_drop_view(ctx, half));
    OK(scene_detach(id));
    return 0;
}

static int submit_list(Fixture *f, CoreList list, uint32_t words)
{
    CoreFence fence;
    CoreStatus status;
    OK(core_submit_list(f->ctx, list, &fence));
    OK(core_wait(f->ctx, fence, CORE_PUBLISHED, 1000));
    OK(core_status(f->ctx, &status));
    CHECK(status.cost == *CONS32_GFX2_FRAME_COST);
    if (words != UINT32_MAX) {
        CHECK(!status.list_words && status.descriptor_words == words);
    }
    return 0;
}

/* Exercise changes in group rounding, clipping, Y, shape, enable and order.
 * A replacement followed by a move must retain all the non-position words. */
static int motion(Fixture *f, CoreList list)
{
    const int32_t x[] = {4, 5, 6, 8, 9, -2, -32768, 32767, 1, 2};
    for (uint32_t i = 0; i < 10; i++) {
        OK(scene_set_position(f->world, 127, x[i], i < 8 ? 0 : -3));
        RUN(submit_list(f, list, 1));
    }
    uint32_t xy[] = {CONS32_SCENE_XY(2, -3)};
    OK(scene_set_position(f->world, 127, 8, 3));
    OK(scene_set_positions(f->world, 127, xy, 1));
    RUN(submit_list(f, list, 0));
    OK(scene_set_sprite(f->world, 127, NULL));
    RUN(submit_list(f, list, 2));
    Cons32SceneSprite sprite = {4, 0, 0, 1, 1, 0, 0};
    OK(scene_set_sprite(f->world, 127, &sprite));
    OK(scene_set_positions(f->world, 127, xy, 1));
    RUN(submit_list(f, list, 2));
    OK(scene_set_scroll(f->world, 0, 5, 3));
    return submit_list(f, list, 1);
}

/* Exercise the commit guard boundary (13 patches plus three commit writes),
 * whole runs, a partial final run and conversion to sparse edits. */
static int ranges(Fixture *f, CoreList list)
{
    const uint32_t sizes[] = {13, 14, 16, 17, 29, 30, 32, 33, 128};
    uint32_t xy[128];
    for (uint32_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        uint32_t n = sizes[i];
        for (uint32_t j = 0; j < n; j++) {
            xy[j] = CONS32_SCENE_XY(j + 1, i + 1);
        }
        OK(scene_set_positions(f->world, 128 - n, xy, n));
        RUN(submit_list(f, list, n));
        OK(scene_set_positions(f->world, 128 - n, xy, n));
        RUN(submit_list(f, list, 0));
    }
    /* Leave a hole and undo one edit. Discard must keep the others. */
    xy[124]++;
    xy[126]++;
    xy[127]++;
    OK(scene_set_positions(f->world, 124, xy + 124, 4));
    OK(scene_set_position(f->world, 126, 127, 9));
    CoreFrame frame;
    OK(core_begin_list(f->ctx, list, &frame));
    OK(core_discard(&frame));
    RUN(submit_list(f, list, 2));
    OK(scene_set_positions(f->world, 125, xy, 3));
    OK(scene_set_sprite(f->world, 127, NULL));
    RUN(submit_list(f, list, 4));
    return submit_list(f, list, 0);
}

static int prepared(Fixture *f)
{
    CoreContext ctx = f->ctx;
    CoreFrame frame;
    CoreFence fence = 9;
    CoreList list;
    CoreView half;
    CoreMeasure before, after;
    CoreRect box = {0, 0, 8, 8};
    OK(core_subview(ctx, f->target, box, &half));
    OK(core_begin_list(ctx, 0, &frame));
    OK(scene_render(&frame, f->target, f->world));
    OK(core_measure(&frame, &before));
    /* An unsuccessful second range must leave the first layout intact. */
    CHECK(scene_render(&frame, half, f->world) == CONS32_DEVICE_NO_SPACE);
    OK(core_compile(&frame, &list));
    OK(core_discard(&frame));
    OK(core_begin_list(ctx, list, &frame));
    OK(core_measure(&frame, &after));
    CHECK(!memcmp(&before, &after, sizeof(before)));
    BUSY(core_submit_list(ctx, list, &fence));
    CHECK(fence == 9);
    BUSY(scene_detach(f->world));
    BUSY(core_release(ctx, f->input));
    BUSY(core_drop_list(ctx, list));
    OK(core_discard(&frame));
    RUN(submit_list(f, list, UINT32_MAX));
    RUN(motion(f, list));
    RUN(ranges(f, list));
    OK(scene_set_position(f->world, 127, 6, 4));
    OK(core_begin_list(ctx, list, &frame));
    BUSY(scene_set_position(f->world, 127, 2, 1));
    OK(core_discard(&frame));
    RUN(submit_list(f, list, 1));
    OK(core_begin_list(ctx, list, &frame));
    OK(draw_fill(&frame, half, box, 42, 0));
    OK(core_measure(&frame, &after));
    CHECK(after.list_words > before.list_words);
    RUN(publish(ctx, &frame));
    CHECK(after.cost == *CONS32_GFX2_FRAME_COST);
    RUN(submit_list(f, list, UINT32_MAX));
    RUN(submit_list(f, list, 0));
    OK(core_drop_view(ctx, half));
    OK(scene_rebind(f->world, f->tiles, &f->cells, 1));
    INVALID(core_submit_list(ctx, list, &fence));
    CHECK(fence == 9);
    OK(core_drop_list(ctx, list));
    INVALID(core_begin_list(ctx, list, &frame));
    return 0;
}

int test_scene(CoreContext ctx)
{
    Fixture f;
    CoreFrame frame;
    CoreStatus status;
    f.ctx = ctx;
    RUN(setup(&f));
    RUN(edits(&f));
    RUN(drafts(&f));
    RUN(custom(&f));
    OK(scene_set_position(f.world, 127, 2, 0));
    OK(core_begin(ctx, &frame));
    OK(scene_render(&frame, f.target, f.world));
    RUN(publish(ctx, &frame));
    OK(core_status(ctx, &status));
    CHECK(!status.list_words && status.descriptor_words == 1);
    RUN(cached(&f, status.cost));
    RUN(repeated(&f));
    RUN(prepared(&f));
    OK(core_release(ctx, f.map));
    OK(core_begin(ctx, &frame));
    INVALID(scene_render(&frame, f.target, f.world));
    OK(core_discard(&frame));
    OK(scene_detach(f.world));
    OK(core_release(ctx, f.input));
    OK(core_release(ctx, f.vram));
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
